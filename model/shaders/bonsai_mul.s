// Bonsai: out = up * silu(gate), both sums of one input (SILU), or out = a * b (attention's gate, floats both).
// 256 values a group (4 a thread), group y = token k. User data: s[0:3] = all GPU memory, then byte offsets:
// s4 = up or a, s5 = gate or b, s6 = out, s7 = max slots of the sums' input (+ k * 512 + 128; SILU only).
// Symbols: SILU, A_STRIDE, B_STRIDE, STRIDE (out), INV_TOP. 16 VGPRs, 16 SGPRs.
.ifndef A_STRIDE
  .set A_STRIDE, 65536
.endif
.ifndef B_STRIDE
  .set B_STRIDE, 65536
.endif
.ifndef STRIDE
  .set STRIDE, 65536
.endif
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mul_i32 s10, s9, A_STRIDE
  s_add_u32 s4, s4, s10
  s_mul_i32 s10, s9, B_STRIDE
  s_add_u32 s5, s5, s10
  s_mul_i32 s10, s9, STRIDE
  s_add_u32 s6, s6, s10
.ifdef SILU
  s_lshl_b32 s10, s9, 9
  s_add_u32 s7, s7, s10
  s_add_u32 s7, s7, 128
  s_buffer_load_dword s11, s[0:3], s7
.endif
  s_lshl_b32 s10, s8, 10
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s10, v1
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s5 offen glc
  s_waitcnt vmcnt(0) & lgkmcnt(0)
.ifdef SILU
  v_mov_b32 v2, s11
  v_mul_f32 v2, INV_TOP, v2
  .irp c, 0, 1, 2, 3
  v_mul_f32 v[8+\c], v[8+\c], v2
  v_mul_f32 v3, 0xbfb8aa3b, v[8+\c]
  v_exp_f32 v3, v3
  v_add_f32 v3, 1.0, v3
  v_rcp_f32 v3, v3
  v_mul_f32 v[8+\c], v[8+\c], v3
  v_mul_f32 v[4+\c], v[4+\c], v2
  .endr
.endif
  .irp c, 0, 1, 2, 3
  v_mul_f32 v[4+\c], v[4+\c], v[8+\c]
  .endr
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s6 offen
  s_endpgm
