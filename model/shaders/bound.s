// After the ternary copy of the token table (sliced.s): the highest and lowest score each token can have.
// The real score is off by about spread * |x|, so FOUR times that is taken each way. Clears the sums.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = whole-number sums, s5 = scale of each token, then spread of each token, TOKENS floats each,
// s6 = output: highest possible scores, s7 = largest lowest possible score (sortable, starts at 0),
// then the sum of x * x (whole number). s8 = group number, v0 = thread 0..63; 4 tokens a thread.
  s_lshl_b32 s8, s8, 10
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s8, v1
  s_add_u32 s9, s7, 4
  s_buffer_load_dword s10, s[0:3], s9
  s_add_u32 s11, s5, TOKENS * 4
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s5 offen
  buffer_load_dwordx4 v[12:15], v1, s[0:3], s11 offen
  v_mov_b32 v20, 0
  v_mov_b32 v21, 0
  v_mov_b32 v22, 0
  v_mov_b32 v23, 0
  v_mov_b32 v3, 0
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  buffer_store_dwordx4 v[20:23], v1, s[0:3], s4 offen
  v_cvt_f32_u32 v2, s10
  v_sqrt_f32 v2, v2
  v_mul_f32 v2, 4.0, v2
  .set k, 0
  .rept 4
  v_cvt_f32_i32 v[4+k], v[4+k]
  v_mul_f32 v[4+k], v[4+k], v[8+k]
  v_mul_f32 v[12+k], v[12+k], v2
  v_add_f32 v[8+k], v[4+k], v[12+k]
  v_sub_f32 v[4+k], v[4+k], v[12+k]
  v_max_f32 v3, v3, v[4+k]
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[8:11], v1, s[0:3], s6 offen
  s_mov_b32 m0, -1
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v2, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_f32 v3, v3, v2
  .endr
  v_readlane_b32 s12, v3, 32
  s_mov_b64 exec, 1
  v_max_f32 v3, s12, v3
  buffer_atomic_umax v3, off, s[0:3], s7
  s_endpgm
