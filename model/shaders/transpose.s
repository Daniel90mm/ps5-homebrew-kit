// Transpose the BF16 token table from [group][chunk][token][8 bf16] to row-major [token][2560 bf16].
// Launch (VOCABULARY/64, 320) groups of 64 threads; runs once on the PS4 GPU (~144 ms, zero FTP re-upload).
// User data: s[0:3] = all GPU memory; s4 = src table, s5 = dst row-major table.
// s6 = group_x (which 64 tokens), s7 = chunk (0..319), v0 = thread 0..63.
  s_mul_i32 s8, s6, 327680
  s_lshl_b32 s9, s7, 10
  s_add_u32 s8, s8, s9
  s_add_u32 s4, s4, s8
  v_lshlrev_b32 v1, 4, v0
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen
  s_lshl_b32 s8, s6, 6
  v_add_i32 v2, vcc, s8, v0
  s_mov_b32 s10, 5120
  v_mul_lo_u32 v2, s10, v2
  s_lshl_b32 s9, s7, 4
  s_add_u32 s5, s5, s9
  s_waitcnt vmcnt(0)
  buffer_store_dwordx4 v[4:7], v2, s[0:3], s5 offen
  s_endpgm
