// End of a prompt pass over LANES tokens: move the position LANES on and clear the norms' largest values.
// Stores positions p .. p + 3 at s5, which the pass's jobs read, one per vector.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = LANES * 2 reduce slots of 256 bytes, each with its max_abs at +128 (see reduce.s); s5 = where the position is.
  s_mov_b64 exec, 1
  s_buffer_load_dword s6, s[0:3], s5
  v_mov_b32 v2, 0
  s_waitcnt lgkmcnt(0)
  s_add_u32 s6, s6, LANES
  v_mov_b32 v4, s6
  s_add_u32 s7, s6, 1
  v_mov_b32 v5, s7
  s_add_u32 s7, s6, 2
  v_mov_b32 v6, s7
  s_add_u32 s7, s6, 3
  v_mov_b32 v7, s7
  .set n, 0
  .rept 2*LANES
  buffer_store_dword v2, off, s[0:3], s4 offset:128 + n*256
  .set n, n + 1
  .endr
  buffer_store_dwordx4 v[4:7], off, s[0:3], s5
  s_endpgm
