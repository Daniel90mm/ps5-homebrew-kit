// Which tokens can still be the best one after lmhead_2b.s: one bit for each token, set when its highest possible score
// reaches the limit. The laptop reads the bits and scores those tokens exactly (falcon_small.py).
// Launch VOCAB // 64 groups of 64 threads. 8 VGPRs, 16 SGPRs.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = highest (fp32), s5 = limit (fp32), s6 = output, 8 bytes a group. s7 = group_x, v0 = thread 0..63.
  s_buffer_load_dword s8, s[0:3], s5
  s_lshl_b32 s9, s7, 8
  s_add_u32 s4, s4, s9
  s_lshl_b32 s9, s7, 3
  s_add_u32 s6, s6, s9
  v_lshlrev_b32 v1, 2, v0
  buffer_load_dword v2, v1, s[0:3], s4 offen glc
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  s_cmp_eq_u32 s8, 0             // no token is surely above 0: the best one may be below it, so score all
  s_cselect_b32 s8, 0xff800000, s8
  v_cmp_le_f32 s[10:11], s8, v2
  v_mov_b32 v4, s10
  v_mov_b32 v5, s11
  s_mov_b64 exec, 1
  buffer_store_dwordx2 v[4:5], off, s[0:3], s6
  s_endpgm
