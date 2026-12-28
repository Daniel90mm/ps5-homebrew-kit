// Exact argmax over a coalesced per-row symmetric INT8 lm_head: [VOCAB/64, WIDTH/16, 64, 16] int8.
// Each 64-thread group scores 64 tokens; every thread reads 16 contiguous bytes (1,024 B/load).
// Symbol: ITERS (WIDTH // 64: 48 for 10B, 32 for 1B). 32 VGPRs, 88 SGPRs.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = lmhead_i8, s5 = final (fp32), s6 = best (8 B: token id, sortable score),
// s7 = lmhead_scales [VOCAB] (fp32). s8 = group_x (0..VOCAB/64-1), v0 = thread 0..63.
  s_mov_b32 s10, ITERS * 4096      // 64 * WIDTH bytes per group
  s_mul_i32 s10, s8, s10
  s_add_u32 s4, s4, s10
  s_lshl_b32 s10, s8, 6
  v_add_i32 v6, vcc, s10, v0       // token index
  v_lshlrev_b32 v1, 4, v0          // v0 * 16 (contiguous 1,024 B per load)
  v_lshlrev_b32 v2, 2, v6
  buffer_load_dword v2, v2, s[0:3], s7 offen
  v_mov_b32 v4, 0
  s_mov_b32 m0, -1

  .macro load_half h
  s_add_u32 s12, s5, (\h)*128
  s_buffer_load_dwordx16 s[16+((\h)%2)*32:31+((\h)%2)*32], s[0:3], s12
  s_add_u32 s12, s12, 64
  s_buffer_load_dwordx16 s[32+((\h)%2)*32:47+((\h)%2)*32], s[0:3], s12
  s_add_u32 s13, s4, (\h)*2048
  buffer_load_dwordx4 v[8+((\h)%2)*8:11+((\h)%2)*8], v1, s[0:3], s13 offen
  buffer_load_dwordx4 v[12+((\h)%2)*8:15+((\h)%2)*8], v1, s[0:3], s13 offen offset:1024
  .endm

  load_half 0
  .set h, 0
  .rept ITERS * 2
    .if h < ITERS * 2 - 1
  load_half h+1
  s_waitcnt vmcnt(2) & lgkmcnt(0)   // scalar loads may come back in any order, so all of them
    .else
  s_waitcnt vmcnt(0) & lgkmcnt(0)
    .endif
    .set j, 0
    .rept 8
  v_bfe_i32 v24, v[8+(h%2)*8+j], 0, 8
  v_bfe_i32 v25, v[8+(h%2)*8+j], 8, 8
  v_bfe_i32 v26, v[8+(h%2)*8+j], 16, 8
  v_bfe_i32 v27, v[8+(h%2)*8+j], 24, 8
  v_cvt_f32_i32 v24, v24
  v_cvt_f32_i32 v25, v25
  v_cvt_f32_i32 v26, v26
  v_cvt_f32_i32 v27, v27
  v_mac_f32 v4, s[16+(h%2)*32+j*4+0], v24
  v_mac_f32 v4, s[16+(h%2)*32+j*4+1], v25
  v_mac_f32 v4, s[16+(h%2)*32+j*4+2], v26
  v_mac_f32 v4, s[16+(h%2)*32+j*4+3], v27
      .set j, j + 1
    .endr
  .set h, h + 1
  .endr

  v_mul_f32 v4, v4, v2             // apply per-row scale
  v_ashrrev_i32 v5, 31, v4         // sortable uint32
  v_or_b32 v5, 0x80000000, v5
  v_xor_b32 v7, v5, v4

  // Wave argmax reduction: (v6 = token id, v7 = sortable score).
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v2, v6 offset:0x1f+\m*1024
  ds_swizzle_b32 v3, v7 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_cmp_gt_u32 vcc, v3, v7
  v_cndmask_b32 v6, v6, v2, vcc
  v_cndmask_b32 v7, v7, v3, vcc
  .endr
  v_readlane_b32 s10, v6, 32
  v_readlane_b32 s11, v7, 32
  s_mov_b64 exec, 1
  v_mov_b32 v24, s10
  v_mov_b32 v25, s11
  v_cmp_gt_u32 vcc, v25, v7
  v_cndmask_b32 v6, v6, v24, vcc
  v_cndmask_b32 v7, v7, v25, vcc
  buffer_atomic_umax_x2 v[6:7], off, s[0:3], s6
  s_endpgm
