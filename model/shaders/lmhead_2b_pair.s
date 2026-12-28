// lmhead_2b.s for two vectors: the 2-bit table is read once. Same arithmetic per vector, so highest and limit
// are bit for bit those of two lmhead_2b.s runs. The popcounts of the planes do not depend on x and are shared.
// Vector 1: x at s5 + 32768, highest at s7 + VOCAB * 4, limit (max_lo, sum_q2) at s8 + 8.
// Symbols: GROUPS (WIDTH // 256), VOCAB, SPREAD. Launch VOCAB // 64 groups of 64 threads. 60 VGPRs, 88 SGPRs.
// User data: s[0:3] = GPU memory; s4 = lmhead_2b, s5 = whole, s6 = lmhead_2b_scales, s7 = highest, s8 = limit, s9 = group_x.
.ifndef SPREAD
  .set SPREAD, 0x40900000          // 4.5
.endif
  s_mov_b32 s10, GROUPS * 4096     // WIDTH * 16 bytes per 64-token group
  s_mul_i32 s10, s9, s10
  s_add_u32 s4, s4, s10
  v_lshlrev_b32 v1, 4, v0          // v0 * 16

  .set i, 0
  .rept 18
  v_mov_b32 v[20+i], 0             // vector 0: acc0[8], acc1[8]; popcnt0 (v36), popcnt1 (v37)
    .set i, i + 1
  .endr
  .set i, 0
  .rept 16
  v_mov_b32 v[40+i], 0             // vector 1: acc0[8], acc1[8]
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
  // 8 dwords of x for each of 4 words k, for both vectors: s[16 + vector * 32 + k * 8 + bit]
  .irp vector, 0, 1
    .irp k, 0, 1, 2, 3
  s_add_u32 s12, s5, (hb / 2) * 256 + (hb % 2) * 32 + \k * 64 + \vector * 32768
  s_buffer_load_dwordx8 s[16+\vector*32+\k*8:23+\vector*32+\k*8], s[0:3], s12
    .endr
  .endr
    .if hb < GROUPS * 2 - 1
  load_2b hb+1
  s_waitcnt vmcnt(2) & lgkmcnt(0)
    .else
  s_waitcnt vmcnt(0) & lgkmcnt(0)
    .endif
    .set p, hb % 2
    .set k, 0
    .rept 4
  v_bcnt_u32_b32 v36, v[4+p*8+k], v36
  v_bcnt_u32_b32 v37, v[8+p*8+k], v37
      .set b, 0
      .rept 8
  v_xor_b32 v38, s[16+k*8+b], v[4+p*8+k]
  v_bcnt_u32_b32 v[20+b], v38, v[20+b]
  v_xor_b32 v38, s[16+k*8+b], v[8+p*8+k]
  v_bcnt_u32_b32 v[28+b], v38, v[28+b]
  v_xor_b32 v39, s[48+k*8+b], v[4+p*8+k]
  v_bcnt_u32_b32 v[40+b], v39, v[40+b]
  v_xor_b32 v39, s[48+k*8+b], v[8+p*8+k]
  v_bcnt_u32_b32 v[48+b], v39, v[48+b]
        .set b, b + 1
      .endr
      .set k, k + 1
    .endr
    .set hb, hb + 1
  .endr

  // out = (-acc0[7]*128 + ... + acc0[0]) + popcnt0 + 2 * ((-acc1[7]*128 + ... + acc1[0]) + popcnt1)
  .macro combine out, tmp, base
  v_sub_i32 \out, vcc, 0, v[\base+7]
  v_sub_i32 \tmp, vcc, 0, v[\base+15]
  .set b, 6
  .rept 7
  v_mad_i32_i24 \out, \out, 2, v[\base+b]
  v_mad_i32_i24 \tmp, \tmp, 2, v[\base+8+b]
    .set b, b - 1
  .endr
  v_add_i32 \out, vcc, \out, v36
  v_add_i32 \tmp, vcc, \tmp, v37
  v_mad_i32_i24 \out, \tmp, 2, \out
  v_cvt_f32_i32 \out, \out
  .endm
  combine v38, v39, 20
  combine v56, v57, 40

  s_lshl_b32 s10, s9, 6
  v_add_i32 v1, vcc, s10, v0       // token id
  v_lshlrev_b32 v1, 2, v1          // token id * 4
  s_mov_b32 s10, VOCAB * 4
  s_add_u32 s10, s6, s10
  s_add_u32 s11, s7, VOCAB * 4     // highest of vector 1
  buffer_load_dword v2, v1, s[0:3], s6 offen
  buffer_load_dword v3, v1, s[0:3], s10 offen
  buffer_load_dword v39, off, s[0:3], s8 offset:4 glc
  buffer_load_dword v57, off, s[0:3], s8 offset:12 glc
  s_waitcnt vmcnt(0)

  .macro bound dot, sumq, lo, hi, highest
  v_cvt_f32_u32 \sumq, \sumq
  v_sqrt_f32 \sumq, \sumq            // ||x_q||
  v_mul_f32 \sumq, SPREAD, \sumq
  v_mul_f32 \dot, \dot, v2            // est
  v_mul_f32 \sumq, \sumq, v3          // err
  v_add_f32 \hi, \dot, \sumq
  v_sub_f32 \lo, \dot, \sumq
  buffer_store_dword \hi, v1, s[0:3], \highest offen
  v_max_f32 \lo, 0.0, \lo             // non-negative so float bits sort as uint32
  .endm
  bound v38, v39, v4, v6, s7
  bound v56, v57, v5, v7, s11
  s_mov_b32 m0, -1
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v8, v4 offset:0x1f+\m*1024
  ds_swizzle_b32 v9, v5 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_f32 v4, v4, v8
  v_max_f32 v5, v5, v9
  .endr
  v_readlane_b32 s10, v4, 32
  v_readlane_b32 s11, v5, 32
  s_mov_b64 exec, 1
  v_max_f32 v4, s10, v4
  v_max_f32 v5, s11, v5
  buffer_atomic_umax v4, off, s[0:3], s8
  buffer_atomic_umax v5, off, s[0:3], s8 offset:8
  s_endpgm
