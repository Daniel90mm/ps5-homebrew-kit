// 2-bit bit-sliced shortlist for Falcon3 lm_head ({-3,-1,+1,+3} built by prep_lmhead.s).
// Computes dot0 = dot(M0, x), dot1 = dot(M1, x), dot = dot0 + 2*dot1 with x from pack.s (whole).
// Writes upper bound hi = est + SPREAD*||x||*spread to highest, and atomically updates limit[0] = max(lo).
// Symbols: GROUPS (WIDTH // 256), VOCAB, SPREAD (float32 hex, default 4.5 = 0x40900000).
// Launch VOCAB // 64 groups of 64 threads. 40 VGPRs, 88 SGPRs.
// User data: s[0:3] = GPU memory; remaining are byte offsets into it.
// s4 = lmhead_2b, s5 = whole, s6 = lmhead_2b_scales, s7 = highest, s8 = limit (max_lo, sum_q2), s9 = group_x.
.ifndef SPREAD
  .set SPREAD, 0x40900000          // 4.5
.endif
  s_mov_b32 s10, GROUPS * 4096     // WIDTH * 16 bytes per 64-token group
  s_mul_i32 s10, s9, s10
  s_add_u32 s4, s4, s10
  v_lshlrev_b32 v1, 4, v0          // v0 * 16

  .set i, 0
  .rept 18
  v_mov_b32 v[20+i], 0             // acc0[0..7], acc1[0..7], popcnt0, popcnt1
    .set i, i + 1
  .endr

  .macro load_2b hb
  s_add_u32 s11, s4, (\hb) * 2048
  buffer_load_dwordx4 v[4+((\hb)%2)*8:7+((\hb)%2)*8], v1, s[0:3], s11 offen
  buffer_load_dwordx4 v[8+((\hb)%2)*8:11+((\hb)%2)*8], v1, s[0:3], s11 offen offset:1024
  .endm

  load_2b 0
  .set hb, 0
  .rept GROUPS * 2
    .if (hb % 2) == 0
  s_add_u32 s12, s5, (hb / 2) * 256
  s_buffer_load_dwordx16 s[16:31], s[0:3], s12
  s_add_u32 s12, s12, 64
  s_buffer_load_dwordx16 s[32:47], s[0:3], s12
  s_add_u32 s12, s12, 64
  s_buffer_load_dwordx16 s[48:63], s[0:3], s12
  s_add_u32 s12, s12, 64
  s_buffer_load_dwordx16 s[64:79], s[0:3], s12
    .endif
    .if hb < GROUPS * 2 - 1
  load_2b hb+1
  s_waitcnt vmcnt(2) & lgkmcnt(0)
    .else
  s_waitcnt vmcnt(0) & lgkmcnt(0)
    .endif
    .set half, hb % 2
    .set p, hb % 2
    .set k, 0
    .rept 4
  v_bcnt_u32_b32 v36, v[4+p*8+k], v36
  v_bcnt_u32_b32 v37, v[8+p*8+k], v37
      .set b, 0
      .rept 8
  v_xor_b32 v38, s[16+k*16+half*8+b], v[4+p*8+k]
  v_bcnt_u32_b32 v[20+b], v38, v[20+b]
  v_xor_b32 v38, s[16+k*16+half*8+b], v[8+p*8+k]
  v_bcnt_u32_b32 v[28+b], v38, v[28+b]
        .set b, b + 1
      .endr
      .set k, k + 1
    .endr
    .set hb, hb + 1
  .endr

  // Combine bit planes: dot0 = (-acc0[7]*128 + ... + acc0[0]) + popcnt0
  v_sub_i32 v38, vcc, 0, v27
  .set b, 6
  .rept 7
  v_mad_i32_i24 v38, v38, 2, v[20+b]
    .set b, b - 1
  .endr
  v_add_i32 v38, vcc, v38, v36

  // dot1 = (-acc1[7]*128 + ... + acc1[0]) + popcnt1
  v_sub_i32 v39, vcc, 0, v35
  .set b, 6
  .rept 7
  v_mad_i32_i24 v39, v39, 2, v[28+b]
    .set b, b - 1
  .endr
  v_add_i32 v39, vcc, v39, v37

  // dot = dot0 + 2 * dot1
  v_mad_i32_i24 v38, v39, 2, v38
  v_cvt_f32_i32 v38, v38

  // Load scale, spread, and sum_q2 (limit+4 with glc for fresh value from pack_last).
  s_lshl_b32 s10, s9, 6
  v_add_i32 v1, vcc, s10, v0        // token id
  v_lshlrev_b32 v1, 2, v1          // token id * 4
  s_mov_b32 s10, VOCAB * 4
  s_add_u32 s10, s6, s10
  buffer_load_dword v2, v1, s[0:3], s6 offen
  buffer_load_dword v3, v1, s[0:3], s10 offen
  buffer_load_dword v39, off, s[0:3], s8 offset:4 glc
  s_waitcnt vmcnt(0)
  v_cvt_f32_u32 v39, v39
  v_sqrt_f32 v39, v39              // ||x_q||
  v_mul_f32 v39, SPREAD, v39
  v_mul_f32 v38, v38, v2           // est
  v_mul_f32 v39, v39, v3           // err
  v_add_f32 v2, v38, v39           // hi
  v_sub_f32 v3, v38, v39           // lo
  buffer_store_dword v2, v1, s[0:3], s7 offen
  v_max_f32 v3, 0.0, v3            // keep non-negative so float bits sort as uint32
  s_mov_b32 m0, -1
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v2, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_f32 v3, v3, v2
  .endr
  v_readlane_b32 s10, v3, 32
  s_mov_b64 exec, 1
  v_max_f32 v3, s10, v3
  buffer_atomic_umax v3, off, s[0:3], s8
  s_endpgm
