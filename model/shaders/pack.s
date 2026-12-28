// Pass 2 of Multi-CU RMS norm + quantize: one 64-thread wave per 256 values (GROUPS <= 32 when reading sum_sq).
// Zero LDS, zero s_barrier. Reads per-group sum_sq and max_abs from reduce slot, packs bit planes into whole,
// writes factor and clears the OTHER ping-pong reduce slot's max_abs.
// Optional EPS (default 1e-5 = 0x3727c5ac).
// With NATURAL: column c goes to bit c % 32 of word c / 32 (as sliced_group.s reads it), not to the order of
// sliced.s. With TOP and INV_TOP (floats): the largest whole number of the planes and 1 over it, default 127.
// With LAST_PICK: also writes float RMS norm vector to s11 and atomically adds sum(q^2) to s10+4.
// With NONORM: skip sum_sq and norm (v8 = 1.0); safe for GROUPS > 32.
// With FLOAT_ONLY: only compute RMS norm and write float vector to s6, clearing s9.
// User data: s[0:3] = GPU memory; remaining are byte offsets into it.
// s4 = temp, s5 = reduce slot, s6 = whole output (or final with FLOAT_ONLY), s7 = factor output (unused with FLOAT_ONLY),
// s8 = 1 / count (float), s9 = other ping-pong slot max_abs offset (cleared to 0).
// LAST_PICK: s10 = limit, s11 = final. group_x = s12 (else s10).
.ifndef EPS
  .set EPS, 0x3727c5ac             // 1e-5
.endif
.ifndef TOP
  .set TOP, 0x42fe0000             // 127.0
  .set INV_TOP, 0x3c010204
.endif
.ifdef LAST_PICK
  s_mov_b32 s13, s12
.else
  s_mov_b32 s13, s10
.endif
  s_lshl_b32 s14, s13, 10
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s14, v1
.ifdef NATURAL
  s_lshl_b32 s15, s13, 10                // values 64k + t of the wave's 256
  v_lshlrev_b32 v11, 2, v0
  v_add_i32 v11, vcc, s15, v11
  .set k, 0
  .rept 4
  buffer_load_dword v[4+k], v11, s[0:3], s4 offen offset:k*256 glc
  .set k, k + 1
  .endr
.else
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
.endif
.ifndef NONORM
  v_mov_b32 v2, 0
  v_cmp_lt_u32 vcc, v0, GROUPS
  s_and_saveexec_b64 s[16:17], vcc
  v_lshlrev_b32 v3, 2, v0
  buffer_load_dword v2, v3, s[0:3], s5 offen glc
  s_mov_b64 exec, s[16:17]
.endif
.ifndef FLOAT_ONLY
  buffer_load_dword v3, off, s[0:3], s5 offset:128 glc
.endif
  s_waitcnt vmcnt(0)
.ifdef NONORM
  v_mov_b32 v8, 1.0
.else
  s_mov_b32 m0, -1
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v11, v2 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v2, v2, v11
  .endr
  v_readlane_b32 s18, v2, 32
  v_add_f32 v2, s18, v2
  v_readfirstlane_b32 s18, v2
  v_mov_b32 v2, s18
  v_mul_f32 v8, s8, v2
  v_add_f32 v8, EPS, v8
  v_rsq_f32 v8, v8                 // 1 / RMS
.endif
.ifdef FLOAT_ONLY
  .set k, 0
  .rept 4
  v_mul_f32 v[4+k], v[4+k], v8
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s6 offen
  s_cmp_eq_u32 s13, 0
  s_cbranch_scc0 pack_done
  s_mov_b64 exec, 1
  v_mov_b32 v12, 0
  buffer_store_dword v12, off, s[0:3], s9
pack_done:
  s_endpgm
.else
  v_rcp_f32 v9, v3
  v_mul_f32 v9, TOP, v9            // 127 / largest
.ifdef LAST_PICK
  .set k, 0
  .rept 4
  v_mul_f32 v[12+k], v[4+k], v8
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[12:15], v1, s[0:3], s11 offen
.endif
  .set k, 0
  .rept 4
  v_mul_f32 v[4+k], v[4+k], v9
  v_rndne_f32 v[4+k], v[4+k]
  v_cvt_i32_f32 v[4+k], v[4+k]
  .set k, k + 1
  .endr
  .set k, 0
  .rept 4
  v_lshlrev_b32 v11, 24, v[4+k]
    .set b, 7
    .rept 8
  v_add_i32 v11, vcc, v11, v11
  v_writelane_b32 v10, vcc_lo, k * 16 + b
  v_writelane_b32 v10, vcc_hi, k * 16 + 8 + b
    .set b, b - 1
    .endr
  .set k, k + 1
  .endr
  s_lshl_b32 s14, s13, 8
  v_lshlrev_b32 v11, 2, v0
  v_add_i32 v11, vcc, s14, v11
  buffer_store_dword v10, v11, s[0:3], s6 offen
.ifdef LAST_PICK
  v_mov_b32 v11, 0
  .set k, 0
  .rept 4
  v_mad_i32_i24 v11, v[4+k], v[4+k], v11
  .set k, k + 1
  .endr
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v12, v11 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_i32 v11, vcc, v11, v12
  .endr
  v_readlane_b32 s18, v11, 32
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  v_add_i32 v11, vcc, s18, v11
  buffer_atomic_add v11, off, s[0:3], s10 offset:4
  s_mov_b64 exec, s[16:17]
.endif
  s_cmp_eq_u32 s13, 0
  s_cbranch_scc0 pack_done
  s_mov_b64 exec, 1
  v_mul_f32 v3, v3, v8
  v_mul_f32 v3, INV_TOP, v3        // 1 / 127
  v_mov_b32 v12, 0
  buffer_store_dword v3, off, s[0:3], s7
  buffer_store_dword v12, off, s[0:3], s9
pack_done:
  s_endpgm
.endif
