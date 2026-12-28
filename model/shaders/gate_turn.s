// Bonsai's linear attention after the state step, and the first half of the turn that follows (turn_low.inc):
// each value head's 128 numbers divided by their RMS, times ssm_norm's weight, times silu(attn_gate). The heads go
// in as [repeat][key head] and are turned as [key head][repeat]. gla_gate.s's arithmetic, its order of sums too.
// Group x = 2 key heads (8 groups), 32 threads each: thread l has values 8 (l % 16) .. + 7 of repeat l / 16.
// Group y = token k. User data: s[0:3] = all GPU memory, then byte offsets: s4 = gla's out, s5 = attn_gate's sums
// as sliced_group.s's 3 parts of 4,096 rows (token k at + k * YSTRIDE), s6 = 128 weights, s7 = max slots of
// attn_gate's input (+ k * 512 + 128), s8 = signs, s9 = out. s10, s11 = group.
// Symbols: YSTRIDE, STRIDE (out), INV_TOP. 48 VGPRs, 16 SGPRs.
.include "turn_low.inc"
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mov_b32 m0, -1
  s_lshl_b32 s12, s11, 15
  s_add_u32 s4, s4, s12
  s_mul_i32 s12, s11, YSTRIDE
  s_add_u32 s5, s5, s12
  s_mul_i32 s12, s11, STRIDE
  s_add_u32 s9, s9, s12
  s_lshl_b32 s12, s11, 9
  s_add_u32 s7, s7, s12
  v_and_b32 v3, 15, v0
  v_lshlrev_b32 v3, 5, v3                 // the thread's place in a head
  v_lshrrev_b32 v2, 5, v0
  s_lshl_b32 s12, s10, 1
  v_add_i32 v2, vcc, s12, v2              // key head
  v_bfe_u32 v4, v0, 4, 1
  v_lshlrev_b32 v4, 4, v4
  v_add_i32 v2, vcc, v2, v4               // head in: key head + 16 * repeat
  v_lshlrev_b32 v2, 9, v2
  v_add_i32 v1, vcc, v2, v3
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[12:15], v1, s[0:3], s4 offen offset:16 glc
  load_parts s5, 16, 4096
  buffer_load_dwordx4 v[40:43], v3, s[0:3], s6 offen
  buffer_load_dwordx4 v[44:47], v3, s[0:3], s6 offen offset:16
  buffer_load_dword v5, off, s[0:3], s7 offset:128 glc
  s_lshl_b32 s12, s10, 11
  v_lshlrev_b32 v1, 5, v0
  s_waitcnt vmcnt(0)
  v_add_i32 v1, vcc, s12, v1              // the thread's place going out
  add_parts 16
  .set i, 0
  .rept 8
  v_mul_f32 v[24+i], v[8+i], v[8+i]
  ds_swizzle_b32 v[32+i], v[24+i] offset:0x1f+8*1024    // values t and t + 64
  .set i, i + 1
  .endr
  s_waitcnt lgkmcnt(0)
  .set i, 0
  .rept 8
  v_add_f32 v[24+i], v[24+i], v[32+i]
  .set i, i + 1
  .endr
  .irp d, 1, 2, 4
    .set i, 0
    .rept 8 / \d / 2
  v_add_f32 v[24+i], v[24+i], v[24+i+\d]
    .set i, i + 2 * \d
    .endr
  .endr
  .irp m, 1, 2, 4
  ds_swizzle_b32 v4, v24 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v24, v24, v4
  .endr
  v_mul_f32 v24, 0x3c000000, v24          // / 128
  v_add_f32 v24, 0x358637bd, v24
  v_rsq_f32 v24, v24
  v_mul_f32 v5, INV_TOP, v5
  .set i, 0
  .rept 8
  v_mul_f32 v[16+i], v[16+i], v5
  v_mul_f32 v4, 0xbfb8aa3b, v[16+i]
  v_exp_f32 v4, v4
  v_add_f32 v4, 1.0, v4
  v_rcp_f32 v4, v4
  v_mul_f32 v[16+i], v[16+i], v4          // silu
  v_mul_f32 v[8+i], v[8+i], v24
  v_mul_f32 v[8+i], v[8+i], v[40+i]
  v_mul_f32 v[8+i], v[8+i], v[16+i]
  .set i, i + 1
  .endr
  low_half s8, s9
  s_endpgm
