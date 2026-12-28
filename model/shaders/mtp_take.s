// A guess of Bonsai's MTP head goes in the token list: tokens[p + 1] = the likeliest token pick_max.s found. Then
// "best" is zeroed for the next guess. One group, one thread. 8 VGPRs, 16 SGPRs.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = best (token, score), s5 = tokens, s6 = the word with p.
  s_buffer_load_dword s10, s[0:3], s6
  s_mov_b64 exec, 1
  buffer_load_dword v1, off, s[0:3], s4 glc
  v_mov_b32 v2, 0
  v_mov_b32 v3, 0
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  s_lshl_b32 s10, s10, 2
  s_add_u32 s10, s10, s5
  buffer_store_dword v1, off, s[0:3], s10 offset:4
  buffer_store_dwordx2 v[2:3], off, s[0:3], s4
  s_endpgm
