// Start vector of a token from a row-major symmetric INT8 token table with per-row float32 scale.
// Symbol: WIDTH (3072 for 10B, 2048 for 1B). Launch WIDTH // 512 groups of 64 threads (8 values/thread).
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = token numbers, s5 = INT8 table [VOCAB, WIDTH], s6 = scales [VOCAB] (fp32),
// s7 = output (fp32), s8 = where the position is. s9 = group_x, v0 = thread 0..63.
  s_buffer_load_dword s10, s[0:3], s8
  s_waitcnt lgkmcnt(0)
  s_lshl_b32 s10, s10, 2
  s_add_u32 s4, s4, s10
  s_buffer_load_dword s11, s[0:3], s4
  s_lshl_b32 s9, s9, 6
  v_add_i32 v1, vcc, s9, v0
  v_lshlrev_b32 v2, 3, v1            // 8 bytes (8 int8) per thread
  v_lshlrev_b32 v3, 5, v1            // 32 bytes (8 fp32) per thread
  s_waitcnt lgkmcnt(0)
  s_lshl_b32 s12, s11, 2
  s_add_u32 s12, s12, s6
  s_buffer_load_dword s13, s[0:3], s12
  s_mov_b32 s12, WIDTH
  s_mul_i32 s12, s11, s12
  s_add_u32 s12, s12, s5
  buffer_load_dwordx2 v[4:5], v2, s[0:3], s12 offen
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  .set k, 0
  .rept 8
  v_bfe_i32 v[8+k], v[4+k/4], (k%4)*8, 8
  v_cvt_f32_i32 v[8+k], v[8+k]
  v_mul_f32 v[8+k], s13, v[8+k]
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[8:11], v3, s[0:3], s7 offen
  buffer_store_dwordx4 v[12:15], v3, s[0:3], s7 offen offset:16
  s_endpgm
