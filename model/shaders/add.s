// Add a layer's whole-number sums, as floats, to the running vector. Clears the sums. 4 values a thread.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = sums, s5 = running vector, s6 = factor, s7 = weight scale (float).
// s8 = group number, v0 = thread 0..63.
  s_lshl_b32 s8, s8, 10
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s8, v1
  s_buffer_load_dword s12, s[0:3], s6
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s5 offen
  .set k, 0
  .rept 4
  v_mov_b32 v[12+k], 0
  .set k, k + 1
  .endr
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  buffer_store_dwordx4 v[12:15], v1, s[0:3], s4 offen
  v_mov_b32 v2, s12
  v_mul_f32 v2, s7, v2
  .set k, 0
  .rept 4
  v_cvt_f32_i32 v[4+k], v[4+k]
  v_mac_f32 v[8+k], v[4+k], v2
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[8:11], v1, s[0:3], s5 offen
  s_endpgm
