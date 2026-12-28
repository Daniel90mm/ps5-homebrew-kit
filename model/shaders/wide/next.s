// Ends a pass of n tokens at p: what the passes of 3 and the guesses' head read later.
// Group y = 0, 1, 2: the final vector of token n - 1 - y, if there is one, to slot (its place + 1) % 8 of the head's ring
// (mtp_history.s). Group y = 3: that of token n - 1 to hook_final, and the position p + n and the two words after it.
// Group x = which 256 floats of 4,096. User data: s[0:3] = all GPU memory, then byte offsets: s4 = the final vectors
// (token k at + k * 32,768), s5 = hook_final, s6 = the ring, s7 = the word with the position, s8 = begin.s's places.
// s9, s10 = group. 8 VGPRs, 24 SGPRs.
  s_buffer_load_dword s11, s[0:3], s8     // p
  s_add_u32 s8, s8, 132
  s_buffer_load_dword s12, s[0:3], s8     // n
  v_lshlrev_b32 v1, 4, v0
  s_waitcnt lgkmcnt(0)
  s_sub_u32 s13, s12, 1                   // the token of this group
  s_cmp_eq_u32 s10, 3
  s_cbranch_scc1 found
  s_cmp_gt_u32 s12, s10
  s_cbranch_scc0 done
  s_sub_u32 s13, s13, s10
  s_add_u32 s14, s11, s13
  s_add_u32 s14, s14, 1
  s_and_b32 s14, s14, 7
  s_lshl_b32 s14, s14, 14
  s_add_u32 s5, s6, s14
found:
  s_lshl_b32 s13, s13, 15
  s_add_u32 s4, s4, s13
  s_lshl_b32 s14, s9, 10
  s_add_u32 s4, s4, s14
  s_add_u32 s5, s5, s14
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
  s_waitcnt vmcnt(0)
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s5 offen
  s_cmp_eq_u32 s10, 3
  s_cbranch_scc0 done
  s_cmp_eq_u32 s9, 0
  s_cbranch_scc0 done
  s_add_u32 s11, s11, s12
  v_mov_b32 v2, s11
  v_add_i32 v2, vcc, v2, v0
  v_lshlrev_b32 v3, 2, v0
  s_mov_b64 exec, 7
  buffer_store_dword v2, v3, s[0:3], s7 offen
done:
  s_endpgm
