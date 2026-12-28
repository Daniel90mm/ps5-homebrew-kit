// Bonsai: add a layer's step to the running vector, normalize it and begin its turn: x += y * scale,
// a = x / rms(x) * weight, then the first half of the Hadamard turn of a * signs (turn_low.inc).
// bonsai_norm.s over 8 waves: 4,096 floats a vector, group x = 512 of them, group y = vector k. The squares are
// added in the order of bonsai_norm.s, so x and a are the same bit for bit.
// PART 1: the add, and the sum of each wave's squares. PART 2, after it: the rest. PART 0 is both: the waves wait
// for each other's sums in memory. They must be zero before; turn_high.s clears those of the next turn.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = x (read and written), s5 = y, sliced_group.s's 3
// parts of 4,096 rows (vector k at + k * YSTRIDE), s6 = weight, s7 = a, s8 = max slots of y's input (+ k * 512 +
// 128; y is multiplied by it / TOP), s9 = slots of this turn: the 8 sums at + k * 512, s10 = signs, s11 = out.
// s12, s13 = group. Symbols: PART, STRIDE (x, a, out), YSTRIDE, INV_TOP, NOADD (x is only read). 48 VGPRs, 32 SGPRs.
.include "turn_low.inc"
.ifndef PART
  .set PART, 0
.endif
.ifndef STRIDE
  .set STRIDE, 32768
.endif
.ifndef YSTRIDE
  .set YSTRIDE, 131072
.endif
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mov_b32 m0, -1
  s_mul_i32 s14, s13, STRIDE
  s_add_u32 s4, s4, s14
  s_add_u32 s7, s7, s14
  s_add_u32 s11, s11, s14
  s_lshl_b32 s14, s13, 9
  s_add_u32 s9, s9, s14
  s_lshl_b32 s15, s12, 11
  v_lshlrev_b32 v1, 5, v0
  v_add_i32 v1, vcc, s15, v1              // thread t of group x: values 512x + 8t ..
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[12:15], v1, s[0:3], s4 offen offset:16 glc
.if PART != 2
  .ifndef NOADD
  s_add_u32 s8, s8, s14
  buffer_load_dword v2, off, s[0:3], s8 offset:128 glc
  s_mul_i32 s14, s13, YSTRIDE
  s_add_u32 s5, s5, s14
  load_parts s5, 16, 4096
  s_waitcnt vmcnt(0)
  add_parts 16
  v_mul_f32 v2, INV_TOP, v2
  .set i, 0
  .rept 8
  v_mac_f32 v[8+i], v[16+i], v2
  .set i, i + 1
  .endr
  buffer_store_dwordx4 v[8:11], v1, s[0:3], s4 offen
  buffer_store_dwordx4 v[12:15], v1, s[0:3], s4 offen offset:16
  .else
  s_waitcnt vmcnt(0)
  .endif
// bonsai_norm.s adds 16 squares a thread one after the other: here two threads, the second goes on from the first.
  v_mov_b32 v3, 0
  .set i, 0
  .rept 8
  v_mac_f32 v3, v[8+i], v[8+i]
  .set i, i + 1
  .endr
  ds_swizzle_b32 v4, v3 offset:0x1f+1*1024
  s_waitcnt lgkmcnt(0)
  .set i, 0
  .rept 8
  v_mac_f32 v4, v[8+i], v[8+i]            // right in the odd threads
  .set i, i + 1
  .endr
  .irp m, 2, 4, 8, 16
  ds_swizzle_b32 v5, v4 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v4, v4, v5
  .endr
  v_readlane_b32 s14, v4, 1
  v_readlane_b32 s15, v4, 33
  v_mov_b32 v4, s14
  v_add_f32 v4, s15, v4
  v_max_f32 v4, 0x0da24260, v4            // 1e-30: never the zero that means "not there yet"
  s_lshl_b32 s15, s12, 2
  s_add_u32 s15, s15, s9
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  buffer_store_dword v4, off, s[0:3], s15 glc
  s_mov_b64 exec, s[16:17]
.endif
.if PART == 1
  s_endpgm
.else
  buffer_load_dwordx4 v[40:43], v1, s[0:3], s6 offen
  buffer_load_dwordx4 v[44:47], v1, s[0:3], s6 offen offset:16
  v_and_b32 v5, 7, v0
  v_lshlrev_b32 v5, 2, v5
  s_movk_i32 s14, 4000                    // tries; without the limit a mistake would freeze the console
sums:
  buffer_load_dword v6, v5, s[0:3], s9 offen glc
  s_waitcnt vmcnt(0) & expcnt(0)
  .if PART == 0
  v_cmp_eq_u32 vcc, 0, v6
  s_or_b32 s15, vcc_lo, vcc_hi
  s_cbranch_scc0 all_there
  s_sub_u32 s14, s14, 1
  s_cmp_lg_u32 s14, 0
  s_cbranch_scc1 sums
  v_mov_b32 v6, 0x7fc00000                // a wave is missing: no number, so that nobody takes the answer for right
all_there:
  .endif
  .set i, 0
  .rept 8
  v_readlane_b32 s[20+i], v6, i
  .set i, i + 1
  .endr
  v_mov_b32 v7, s20
  v_add_f32 v7, s21, v7
  .irp i, 22, 24, 26
  v_mov_b32 v4, s\i
  v_add_f32 v4, s[\i+1], v4
  v_add_f32 v7, v7, v4
  .endr
  v_mul_f32 v7, 0x39800000, v7            // / 4,096
  v_add_f32 v7, 0x358637bd, v7            // eps 1e-6
  v_rsq_f32 v7, v7
  s_waitcnt expcnt(0)                     // x is stored
  .set i, 0
  .rept 8
  v_mul_f32 v[8+i], v[8+i], v7
  v_mul_f32 v[8+i], v[8+i], v[40+i]
  .set i, i + 1
  .endr
  buffer_store_dwordx4 v[8:11], v1, s[0:3], s7 offen
  buffer_store_dwordx4 v[12:15], v1, s[0:3], s7 offen offset:16
  low_half s10, s11
  s_endpgm
.endif
