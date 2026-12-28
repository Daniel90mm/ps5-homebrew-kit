// Bonsai: up * silu(gate), both sums of one input (SILU), or a * b, and the first half of the turn of that
// (turn_low.inc). bonsai_mul.s's arithmetic. Group x = 512 values, group y = vector k.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = up or a, s5 = gate or b, s6 = max slots of the sums'
// input (+ k * 512 + 128; SILU only), s7 = signs, s8 = out. s9, s10 = group.
// Symbols: SILU, A_STRIDE, B_STRIDE, STRIDE (out), INV_TOP. 32 VGPRs, 16 SGPRs.
.include "turn_low.inc"
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mov_b32 m0, -1
  s_mul_i32 s11, s10, A_STRIDE
  s_add_u32 s4, s4, s11
  s_mul_i32 s11, s10, B_STRIDE
  s_add_u32 s5, s5, s11
  s_mul_i32 s11, s10, STRIDE
  s_add_u32 s8, s8, s11
  s_lshl_b32 s11, s9, 11
  v_lshlrev_b32 v1, 5, v0
  v_add_i32 v1, vcc, s11, v1
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[12:15], v1, s[0:3], s4 offen offset:16 glc
  buffer_load_dwordx4 v[16:19], v1, s[0:3], s5 offen glc
  buffer_load_dwordx4 v[20:23], v1, s[0:3], s5 offen offset:16 glc
.ifdef SILU
  s_lshl_b32 s11, s10, 9
  s_add_u32 s6, s6, s11
  buffer_load_dword v2, off, s[0:3], s6 offset:128 glc
.endif
  s_waitcnt vmcnt(0)
.ifdef SILU
  v_mul_f32 v2, INV_TOP, v2
  .set i, 0
  .rept 8
  v_mul_f32 v[16+i], v[16+i], v2
  v_mul_f32 v3, 0xbfb8aa3b, v[16+i]
  v_exp_f32 v3, v3
  v_add_f32 v3, 1.0, v3
  v_rcp_f32 v3, v3
  v_mul_f32 v[16+i], v[16+i], v3
  v_mul_f32 v[8+i], v[8+i], v2
  .set i, i + 1
  .endr
.endif
  .set i, 0
  .rept 8
  v_mul_f32 v[8+i], v[8+i], v[16+i]
  .set i, i + 1
  .endr
  low_half s7, s8
  s_endpgm
