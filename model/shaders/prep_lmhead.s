// One-time GPU prep for Falcon3 lm_head:
// 1. Transposes lmhead_i8 [VOCAB/64, WIDTH/16, 64, 16] into row-major lmhead_rm [VOCAB, WIDTH].
// 2. Builds a 2-bit bit-sliced copy lmhead_2b [VOCAB/64, WIDTH/128, 64, 8 dwords] ({-3,-1,+1,+3},
//    sign-bit encoded: b1 = is_neg, b0 = is_neg ^ is_small with threshold = row RMS).
// 3. Computes per-token least-squares scale and residual spread into lmhead_2b_scales.
// Symbols: WIDTH, VOCAB, INV_WIDTH (float32 hex of 1.0/WIDTH). Launch VOCAB // 64 groups of 64 threads. 32 VGPRs, 24 SGPRs.
// User data: s[0:3] = GPU memory; remaining are byte offsets into it.
// s4 = lmhead_i8, s5 = lmhead_scales, s6 = lmhead_rm, s7 = lmhead_2b, s8 = lmhead_2b_scales, s9 = group_x.
  s_mov_b32 s10, WIDTH * 64
  s_mul_i32 s10, s9, s10
  s_add_u32 s4, s4, s10            // lmhead_i8 base for this 64-token group
  s_add_u32 s11, s6, s10           // lmhead_rm base for this 64-token group
  s_mov_b32 s10, WIDTH * 16
  s_mul_i32 s10, s9, s10
  s_add_u32 s12, s7, s10           // lmhead_2b base for this 64-token group

  s_lshl_b32 s10, s9, 6
  v_add_i32 v10, vcc, s10, v0      // token id
  v_lshlrev_b32 v11, 2, v10        // token id * 4
  v_lshlrev_b32 v1, 4, v0          // v0 * 16
  s_mov_b32 s10, WIDTH
  v_mul_lo_u32 v24, s10, v0        // v0 * WIDTH (offset inside group's lmhead_rm)

  // Pass 1: copy lmhead_i8 -> lmhead_rm and accumulate sum(w^2) in int8 units.
  v_mov_b32 v2, 0
  .set c16, 0
  .rept WIDTH / 16
  s_add_u32 s10, s4, c16 * 1024
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s10 offen
  s_waitcnt vmcnt(0)
  buffer_store_dwordx4 v[4:7], v24, s[0:3], s11 offen offset:c16 * 16
    .set d, 0
    .rept 4
      .set k, 0
      .rept 4
  v_bfe_i32 v12, v[4+d], k * 8, 8
  v_cvt_f32_i32 v12, v12
  v_mac_f32 v2, v12, v12
        .set k, k + 1
      .endr
      .set d, d + 1
    .endr
    .set c16, c16 + 1
  .endr

  // std = sqrt(max(sum_w2 / WIDTH, 1e-10))
  v_mul_f32 v3, INV_WIDTH, v2
  v_max_f32 v3, 0x2edbe6ff, v3     // 1e-10
  v_sqrt_f32 v3, v3

  // Pass 2: build 2-bit sign-bit planes M0 (b0), M1 (b1) and accumulate sum(w*q), sum(q^2).
  v_mov_b32 v8, 0                  // sum_wq
  v_mov_b32 v9, 0                  // sum_q2
  v_mov_b32 v29, 0x40400000        // 3.0
  v_mov_b32 v30, 1.0
  v_mov_b32 v31, -1.0

  .set hb, 0
  .rept WIDTH / 128
    .set k, 0
    .rept 4
  v_mov_b32 v[16+k], 0             // M0[k]
  v_mov_b32 v[20+k], 0             // M1[k]
      .set k, k + 1
    .endr
    .set u, 0
    .rept 8
  s_add_u32 s10, s4, (hb * 8 + u) * 1024
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s10 offen
  s_waitcnt vmcnt(0)
      .set d, 0
      .rept 4
  v_mov_b32 v15, 1 << (u * 4 + d)
        .set k, 0
        .rept 4
  v_bfe_i32 v12, v[4+d], k * 8, 8
  v_cvt_f32_i32 v12, v12
  v_cmp_gt_f32 vcc, 0.0, v12       // vcc = is_neg (wf < 0)
  v_cndmask_b32 v26, 0, v15, vcc
  v_or_b32 v[20+k], v[20+k], v26   // M1[k] |= is_neg ? bit : 0
  v_cndmask_b32 v27, v30, v31, vcc // sign = is_neg ? -1.0 : +1.0
  v_cmp_le_f32 s[14:15], |v12|, v3 // s[14:15] = is_small (|wf| <= std)
  v_cndmask_b32 v28, v29, v30, s[14:15] // mag = is_small ? 1.0 : 3.0
  v_mul_f32 v14, v27, v28          // q2f = sign * mag
  s_xor_b64 s[16:17], vcc, s[14:15] // is_neg ^ is_small
  v_cndmask_b32 v26, 0, v15, s[16:17]
  v_or_b32 v[16+k], v[16+k], v26   // M0[k] |= (is_neg ^ is_small) ? bit : 0
  v_mac_f32 v8, v12, v14
  v_mac_f32 v9, v14, v14
          .set k, k + 1
        .endr
        .set d, d + 1
      .endr
      .set u, u + 1
    .endr
  s_add_u32 s13, s12, hb * 2048
  buffer_store_dwordx4 v[16:19], v1, s[0:3], s13 offen
  buffer_store_dwordx4 v[20:23], v1, s[0:3], s13 offen offset:1024
    .set hb, hb + 1
  .endr

  // alpha = sum_wq / sum_q2, spread = sqrt(max(sum_w2 - alpha * sum_wq, 0) / WIDTH)
  buffer_load_dword v25, v11, s[0:3], s5 offen
  v_rcp_f32 v14, v9
  v_mul_f32 v24, v8, v14           // alpha (in int8 units)
  v_mad_f32 v15, -v24, v8, v2      // sum_w2 - alpha * sum_wq
  v_max_f32 v15, 0.0, v15
  v_mul_f32 v15, INV_WIDTH, v15
  v_sqrt_f32 v15, v15              // residual spread (in int8 units)
  s_waitcnt vmcnt(0)
  v_mul_f32 v24, v24, v25          // final scale
  v_mul_f32 v15, v15, v25          // final spread
  s_mov_b32 s10, VOCAB * 4
  s_add_u32 s10, s8, s10
  buffer_store_dword v24, v11, s[0:3], s8 offen
  buffer_store_dword v15, v11, s[0:3], s10 offen
  s_endpgm
