// Test guess source: tokens[p + k] = guesses[p + k], a table the laptop wrote beforehand.
// Symbol: LANES. One group, one thread. 8 VGPRs, 16 SGPRs.
// User data: s[0:3] = all GPU memory; s4 = guesses, s5 = tokens, s6 = position (byte offsets).
  s_buffer_load_dword s10, s[0:3], s6
  s_mov_b64 exec, 1
  s_waitcnt lgkmcnt(0)
  s_lshl_b32 s10, s10, 2
  s_add_u32 s4, s4, s10
  s_add_u32 s5, s5, s10
  .set k, 1
  .rept LANES - 1
  buffer_load_dword v[k], off, s[0:3], s4 offset:k*4
    .set k, k + 1
  .endr
  s_waitcnt vmcnt(0)
  .set k, 1
  .rept LANES - 1
  buffer_store_dword v[k], off, s[0:3], s5 offset:k*4
    .set k, k + 1
  .endr
  s_endpgm
