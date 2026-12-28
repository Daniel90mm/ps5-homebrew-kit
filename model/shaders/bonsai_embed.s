// Bonsai's embedding rows of LANES tokens as floats (z). The vector the model uses is signs * H z: hadamard.s
// (NOSIGNS) and bonsai_mul.s (times the signs) do that next. A row is PQ2_0 blocks of 34 bytes: an FP16 scale,
// then 128 trits of 2 bits, lowest first; a weight is (bits - 1) * scale. Thread = 8 values (one 16-bit word of
// codes), group x = which 512 values, group y = vector k. User data: s[0:3] = all GPU memory, then byte offsets:
// s4 = the table, s5 = tokens, s6 = out (vector k at + k * STRIDE), s7 = the word with p.
// Symbols: ROW (bytes a row), STRIDE. 16 VGPRs, 24 SGPRs.
.ifndef STRIDE
  .set STRIDE, 65536
.endif
  s_buffer_load_dword s10, s[0:3], s7     // p
  s_waitcnt lgkmcnt(0)
  s_add_u32 s10, s10, s9
  s_lshl_b32 s10, s10, 2
  s_add_u32 s10, s10, s5
  s_buffer_load_dword s11, s[0:3], s10    // tokens[p + k]
  s_mul_i32 s12, s9, STRIDE
  s_add_u32 s6, s6, s12
  s_waitcnt lgkmcnt(0)
  s_mul_i32 s11, s11, ROW
  s_add_u32 s4, s4, s11                   // the token's row
  s_lshl_b32 s12, s8, 6
  v_add_i32 v1, vcc, s12, v0              // word of codes in the row
  v_lshrrev_b32 v2, 4, v1                 // its block
  v_mul_u32_u24 v2, 34, v2
  v_and_b32 v3, 15, v1
  v_lshlrev_b32 v3, 1, v3
  v_add_i32 v3, vcc, v3, v2
  buffer_load_ushort v4, v2, s[0:3], s4 offen             // the block's scale
  buffer_load_ushort v5, v3, s[0:3], s4 offen offset:2    // 8 codes
  s_waitcnt vmcnt(0)
  v_cvt_f32_f16 v4, v4
  .set i, 0
  .rept 8
  v_bfe_u32 v6, v5, 2*i, 2
  v_cvt_f32_i32 v7, v6
  v_add_f32 v7, -1.0, v7
  v_mul_f32 v[8+i], v7, v4
  .set i, i + 1
  .endr
  v_lshlrev_b32 v1, 5, v1                 // 8 floats a word
  buffer_store_dwordx4 v[8:11], v1, s[0:3], s6 offen
  buffer_store_dwordx4 v[12:15], v1, s[0:3], s6 offen offset:16
  s_endpgm
