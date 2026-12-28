// Attention for one token, second half: put the parts of attend.s together. One wave a query head.
// Each part was weighed against its own largest score; here all are weighed against the largest of all.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = parts, s5 = output, s6 = where the position is. s7 = query head, v0 = thread 0..63.
  s_buffer_load_dword s8, s[0:3], s6
  s_lshr_b32 s9, s7, 2
  s_lshl_b32 s9, s9, 19            // 128 parts of 4,096 bytes a key head
  s_and_b32 s10, s7, 3
  s_add_u32 s4, s4, s9
  s_lshl_b32 s11, s10, 9
  s_lshl_b32 s12, s10, 3
  s_add_u32 s12, s12, 2048
  s_add_u32 s12, s12, s4           // largest score and sum
  s_add_u32 s4, s4, s11            // values
  s_lshl_b32 s11, s7, 9
  s_add_u32 s5, s5, s11
  v_lshlrev_b32 v1, 2, v0
  v_mov_b32 v2, 0
  v_mov_b32 v3, 0
  v_mov_b32 v4, 0                  // sum
  v_mov_b32 v5, 0xff800000         // largest score so far
  s_waitcnt lgkmcnt(0)
  s_lshr_b32 s8, s8, 4             // last part
  s_mov_b32 s13, 0
more:
  .set k, 0
  .rept 4
  buffer_load_dword v[8+k*4], v1, s[0:3], s4 offen glc
  buffer_load_dword v[9+k*4], v1, s[0:3], s4 offen offset:256 glc
  buffer_load_dwordx2 v[10+k*4:11+k*4], off, s[0:3], s12 glc
  s_add_u32 s4, s4, 4096
  s_add_u32 s12, s12, 4096
  .set k, k + 1
  .endr
  s_waitcnt vmcnt(0)
  .set k, 0
  .rept 4
  v_max_f32 v6, v5, v[10+k*4]
  v_sub_f32 v7, v5, v6
  v_exp_f32 v7, v7
  v_sub_f32 v24, v[10+k*4], v6
  v_exp_f32 v24, v24
  v_mov_b32 v5, v6
  v_mul_f32 v2, v2, v7
  v_mul_f32 v3, v3, v7
  v_mul_f32 v4, v4, v7
  v_mac_f32 v2, v24, v[8+k*4]
  v_mac_f32 v3, v24, v[9+k*4]
  v_mac_f32 v4, v24, v[11+k*4]
  s_add_u32 s13, s13, 1
  s_cmp_gt_u32 s13, s8
  s_cbranch_scc1 done
  .set k, k + 1
  .endr
  s_branch more
done:
  v_rcp_f32 v4, v4
  v_mul_f32 v2, v2, v4
  v_mul_f32 v3, v3, v4
  buffer_store_dword v2, v1, s[0:3], s5 offen
  buffer_store_dword v3, v1, s[0:3], s5 offen offset:256
  s_endpgm
