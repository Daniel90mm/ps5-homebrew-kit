// Begins a pass of up to 16 tokens at p. Writes words: the places p .. p + 15; at + 132 how many tokens count: 16, or
// fewer when the place to stop at (the word at + 128) comes before; at + 192 the places p - 2 .. p + 13, whose rows the
// guesses' head gets. One group.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = the word with p, s5 = the places. 4 VGPRs, 16 SGPRs.
  s_add_u32 s9, s5, 128
  s_buffer_load_dword s8, s[0:3], s4
  s_buffer_load_dword s10, s[0:3], s9
  v_lshlrev_b32 v1, 2, v0
  s_waitcnt lgkmcnt(0)
  s_sub_u32 s10, s10, s8
  s_min_u32 s10, s10, 16
  s_max_u32 s10, s10, 1                   // never none: the state shader counts down from it
  v_mov_b32 v3, s8
  v_add_i32 v3, vcc, v0, v3
  v_mov_b32 v2, s10
  s_mov_b64 exec, 0xffff
  buffer_store_dword v3, v1, s[0:3], s5 offen
  v_add_i32 v0, vcc, -2, v3
  buffer_store_dword v0, v1, s[0:3], s5 offen offset:192
  s_mov_b64 exec, 1
  buffer_store_dword v2, off, s[0:3], s5 offset:132
  s_endpgm
