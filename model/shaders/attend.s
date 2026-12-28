// Attention for one token, first half (16 positions a wave).
// 64 threads = 4 query heads x 16 positions for scores, then 4 steps of 4 positions for values.
// No local memory, no barriers, 48 VGPRs, 48 SGPRs. Keys and values are 16-bit floats, see rotate.s.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = queries, s5 = key cache of the layer, s6 = value cache, s7 = parts, s8 = where the position is.
// s9 = which 16 positions (0..CONTEXT/16-1), s10 = key head (0..4), v0 = thread 0..63.
// A part is 4,096 bytes: 4 x 128 floats, then for each query head its largest score and its sum.
  s_buffer_load_dword s11, s[0:3], s8
  s_mov_b32 m0, -1
  s_lshl_b32 s12, s9, 4
  s_lshl_b32 s13, s10, 11
  s_add_u32 s4, s4, s13
  s_waitcnt lgkmcnt(0)
  s_cmp_gt_u32 s12, s11
  s_cbranch_scc1 done
  s_mul_i32 s13, s10, CONTEXT*256
  s_lshr_b32 s14, s9, 2
  s_lshl_b32 s14, s14, 14
  s_add_u32 s13, s13, s14
  s_add_u32 s5, s5, s13
  s_add_u32 s6, s6, s13
  s_and_b32 s14, s9, 3
  s_lshl_b32 s15, s14, 7
  s_add_u32 s5, s5, s15
  s_lshl_b32 s15, s14, 12
  s_add_u32 s6, s6, s15

  // Scores: 4 query heads x 16 positions; 16 steps of 8 values, 2-deep pipelined.
  v_and_b32 v1, 15, v0
  v_lshlrev_b32 v1, 3, v1
  v_and_b32 v10, 48, v0
  v_mov_b32 v2, 0
  .macro key_q_load n
  s_add_u32 s15, s5, (\n)*1024
  tbuffer_load_format_xyzw v[16+(\n)%2*8:19+(\n)%2*8], v1, s[0:3], dfmt:12, nfmt:7, s15 offen glc
  tbuffer_load_format_xyzw v[20+(\n)%2*8:23+(\n)%2*8], v1, s[0:3], dfmt:12, nfmt:7, s15 offen offset:512 glc
  s_add_u32 s14, s4, (\n)*128
  buffer_load_dwordx4 v[32+(\n)%2*8:35+(\n)%2*8], v10, s[0:3], s14 offen glc
  buffer_load_dwordx4 v[36+(\n)%2*8:39+(\n)%2*8], v10, s[0:3], s14 offen offset:64 glc
  .endm
  key_q_load 0
  .set n, 0
  .rept 16
    .if n < 15
  key_q_load n+1
  s_waitcnt vmcnt(4)
    .else
  s_waitcnt vmcnt(0)
    .endif
    .set k, 0
    .rept 8
  v_mac_f32 v2, v[32+(n%2)*8+k], v[16+(n%2)*8+k]
    .set k, k + 1
    .endr
  .set n, n + 1
  .endr

  // Prefetch all 4 value steps (16 positions x 128 values) while computing softmax.
  v_lshlrev_b32 v1, 3, v0
  .macro value_load n
  s_add_u32 s15, s6, (\n)*1024
  tbuffer_load_format_xyzw v[16+(\n)*8:19+(\n)*8], v1, s[0:3], dfmt:12, nfmt:7, s15 offen glc
  tbuffer_load_format_xyzw v[20+(\n)*8:23+(\n)*8], v1, s[0:3], dfmt:12, nfmt:7, s15 offen offset:512 glc
  .endm
  value_load 0
  value_load 1
  value_load 2
  value_load 3

  // Softmax inside each 16-lane query head (m = 1, 2, 4, 8).
  v_and_b32 v6, 15, v0
  v_add_i32 v6, vcc, s12, v6
  v_mov_b32 v7, 0xff800000
  v_cmp_ge_u32 vcc, s11, v6
  v_mul_f32 v2, 0.1275174319, v2   // log2(e) / sqrt(128)
  v_cndmask_b32 v2, v7, v2, vcc
  v_mov_b32 v3, v2
  .irp m, 1, 2, 4, 8
  ds_swizzle_b32 v5, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_f32 v3, v3, v5
  .endr
  v_sub_f32 v2, v2, v3
  v_exp_f32 v2, v2
  v_mov_b32 v4, v2
  .irp m, 1, 2, 4, 8
  ds_swizzle_b32 v5, v4 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v4, v4, v5
  .endr
  .set q, 0
  .rept 4
  v_readlane_b32 s[16+q], v3, q*16
  v_readlane_b32 s[20+q], v4, q*16
  .set q, q + 1
  .endr

  // Mix: 4 steps of 4 positions.
  .set q, 0
  .rept 8
  v_mov_b32 v[8+q], 0
  .set q, q + 1
  .endr
  .set n, 0
  .rept 4
    .set k, 0
    .rept 16
  v_readlane_b32 s[24+k], v2, (k/4)*16+n*4+(k%4)
    .set k, k + 1
    .endr
  s_waitcnt vmcnt((3-n)*2)
    .set k, 0
    .rept 16
  v_mac_legacy_f32 v[8+k/4], s[24+k], v[16+n*8+k%4]
  v_mac_legacy_f32 v[12+k/4], s[24+k], v[20+n*8+k%4]
    .set k, k + 1
    .endr
  .set n, n + 1
  .endr

  s_lshl_b32 s13, s10, 7
  s_add_u32 s13, s13, s9
  s_lshl_b32 s13, s13, 12
  s_add_u32 s7, s7, s13
  v_lshlrev_b32 v1, 2, v0
  .set q, 0
  .rept 4
  buffer_store_dword v[8+q], v1, s[0:3], s7 offen offset:q*512
  buffer_store_dword v[12+q], v1, s[0:3], s7 offen offset:q*512+256
  .set q, q + 1
  .endr
  s_mov_b64 exec, 1
  .set q, 0
  .rept 4
  v_mov_b32 v[16+q*2], s[16+q]
  v_mov_b32 v[17+q*2], s[20+q]
  buffer_store_dwordx2 v[16+q*2:17+q*2], off, s[0:3], s7 offset:2048+q*8
  .set q, q + 1
  .endr
done:
  s_endpgm
