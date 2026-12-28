// End of a step: write the best token as the next one, clear the best, and move one position on (two with PAIR).
// Stores [position, position + 1] at s7 and clears reduce max_abs slots at s8. With PROMPT defined the next token is already there.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = best (see score.s), s5 = token numbers, s6 = the shortlist's limit and length, s7 = where the position is,
// s8 = reduce scratch base (slots at +128, +384, +640, +896).
  s_mov_b64 exec, 1
  s_buffer_load_dword s9, s[0:3], s7
  v_mov_b32 v2, 0
  v_mov_b32 v3, 0
  s_waitcnt lgkmcnt(0)
.ifdef PAIR
  s_add_u32 s9, s9, 2
.else
  s_add_u32 s9, s9, 1
.endif
  v_mov_b32 v4, s9
  s_add_u32 s10, s9, 1
  v_mov_b32 v5, s10
.ifndef PROMPT
  s_lshl_b32 s11, s9, 2
  s_add_u32 s5, s5, s11
  buffer_load_dword v1, off, s[0:3], s4 glc
  s_waitcnt vmcnt(0)
  buffer_store_dword v1, off, s[0:3], s5
  buffer_store_dwordx2 v[2:3], off, s[0:3], s4
  buffer_store_dwordx2 v[2:3], off, s[0:3], s6
.endif
  buffer_store_dword v2, off, s[0:3], s8 offset:128
  buffer_store_dword v2, off, s[0:3], s8 offset:384
  buffer_store_dword v2, off, s[0:3], s8 offset:640
  buffer_store_dword v2, off, s[0:3], s8 offset:896
  buffer_store_dwordx2 v[4:5], off, s[0:3], s7
  s_endpgm
