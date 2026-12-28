// Attention for one token, second half, HEAD_DIM = 256: combine the parts of attend256.s.
// One wave per query head. Symbol: GQA (3 for 10B, 2 for 1B). 32 VGPRs, 24 SGPRs.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = parts, s5 = output, s6 = where the position is. s7 = query head, v0 = thread 0..63.
  s_buffer_load_dword s8, s[0:3], s6
  .if GQA == 2
  s_lshr_b32 s9, s7, 1
  s_and_b32 s10, s7, 1
  .else
  s_mov_b32 s9, 0
  s_mov_b32 s10, s7
gqa_div:
  s_cmp_lt_u32 s10, GQA
  s_cbranch_scc1 gqa_done
  s_sub_u32 s10, s10, GQA
  s_add_u32 s9, s9, 1
  s_branch gqa_div
gqa_done:
  .endif
  s_lshl_b32 s9, s9, 20            // 128 parts of 8,192 bytes (1 MB) per key head
  s_add_u32 s4, s4, s9
  s_lshl_b32 s11, s10, 10          // 1,024 B (256 floats) per query slot
  s_lshl_b32 s12, s10, 3           // 8 B (max, sum) per query slot
  s_add_u32 s12, s12, 4096
  s_add_u32 s12, s12, s4
  s_add_u32 s4, s4, s11
  s_lshl_b32 s11, s7, 10           // 1,024 B per head in output
  s_add_u32 s5, s5, s11
  v_lshlrev_b32 v1, 2, v0
  v_mov_b32 v2, 0
  v_mov_b32 v3, 0
  v_mov_b32 v4, 0
  v_mov_b32 v5, 0
  v_mov_b32 v6, 0                  // sum
  v_mov_b32 v7, 0xff800000         // largest score so far
  s_waitcnt lgkmcnt(0)
  s_lshr_b32 s8, s8, 4             // last part
  s_min_u32 s8, s8, 127            // there are no more, whatever the word with the position holds
  s_mov_b32 s13, 0
more:
  .set k, 0
  .rept 2
    .set c, 0
    .rept 4
  buffer_load_dword v[8+k*8+c], v1, s[0:3], s4 offen offset:c*256 glc
      .set c, c + 1
    .endr
  buffer_load_dwordx2 v[12+k*8:13+k*8], off, s[0:3], s12 glc
  s_add_u32 s4, s4, 8192
  s_add_u32 s12, s12, 8192
  .set k, k + 1
  .endr
  s_waitcnt vmcnt(0)
  .set k, 0
  .rept 2
  v_max_f32 v22, v7, v[12+k*8]
  v_sub_f32 v23, v7, v22
  v_exp_f32 v23, v23
  v_sub_f32 v24, v[12+k*8], v22
  v_exp_f32 v24, v24
  v_mov_b32 v7, v22
  v_mul_f32 v2, v2, v23
  v_mul_f32 v3, v3, v23
  v_mul_f32 v4, v4, v23
  v_mul_f32 v5, v5, v23
  v_mul_f32 v6, v6, v23
  v_mac_f32 v2, v24, v[8+k*8]
  v_mac_f32 v3, v24, v[9+k*8]
  v_mac_f32 v4, v24, v[10+k*8]
  v_mac_f32 v5, v24, v[11+k*8]
  v_mac_f32 v6, v24, v[13+k*8]
  s_add_u32 s13, s13, 1
  s_cmp_gt_u32 s13, s8
  s_cbranch_scc1 done
  .set k, k + 1
  .endr
  s_branch more
done:
  v_rcp_f32 v6, v6
  v_mul_f32 v2, v2, v6
  v_mul_f32 v3, v3, v6
  v_mul_f32 v4, v4, v6
  v_mul_f32 v5, v5, v6
  .set c, 0
  .rept 4
  buffer_store_dword v[2+c], v1, s[0:3], s5 offen offset:c*256
    .set c, c + 1
  .endr
  s_endpgm
