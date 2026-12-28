// The start vector of a token, from the row-major BF16 token table (5,120 bytes/token) that score.s reads.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = token numbers, one a position, s5 = row-major token table, s6 = output, s7 = where the position is.
// s8 = group number 0..4, v0 = thread 0..63. A thread does 8 values.
  s_buffer_load_dword s9, s[0:3], s7
  s_waitcnt lgkmcnt(0)
  s_lshl_b32 s9, s9, 2
  s_add_u32 s4, s4, s9
  s_buffer_load_dword s10, s[0:3], s4
  s_lshl_b32 s8, s8, 6
  v_add_i32 v1, vcc, s8, v0
  v_lshlrev_b32 v2, 5, v1
  v_lshlrev_b32 v1, 4, v1
  s_waitcnt lgkmcnt(0)
  s_mul_i32 s11, s10, 5120
  s_add_u32 s11, s11, s5
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s11 offen
  s_waitcnt vmcnt(0)
  .set k, 0
  .rept 4
  v_lshlrev_b32 v[8+k*2], 16, v[4+k]
  v_and_b32 v[9+k*2], 0xffff0000, v[4+k]
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[8:11], v2, s[0:3], s6 offen
  buffer_store_dwordx4 v[12:15], v2, s[0:3], s6 offen offset:16
  s_endpgm
