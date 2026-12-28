// Pass 1 of Multi-CU RMS norm + quantize: one 64-thread wave per 256 values (10 for WIDTH, 27 for HIDDEN).
// Zero LDS, zero s_barrier. Writes weighted vector to temp, per-group sum_sq to reduce[group], atomic max to reduce+128.
// Optional FUSED + ADD or FUSED + GATE (matching quantize.s), SILU (inside GATE), NONORM (skip norm & sum_sq; safe for GROUPS > 32).
// User data: s[0:3] = GPU memory; remaining are byte offsets into it.
// s4 = vector (or gate_sum), s5 = norm weights (unused with NONORM), s6 = temp output, s7 = reduce slot.
// ADD: s8 = out_sum, s9 = factor, s10 = weight scale. group_x = s11.
// GATE: s8 = up_sum, s9 = factor, s10 = gate scale, s11 = up scale. group_x = s12.
// Plain: group_x = s8.
.ifdef GATE
  s_mov_b32 s13, s12
.else
  .ifdef ADD
  s_mov_b32 s13, s11
  .else
  s_mov_b32 s13, s8
  .endif
.endif
  s_lshl_b32 s14, s13, 10
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s14, v1
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
.ifndef NONORM
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s5 offen
.endif
.ifdef FUSED
  s_buffer_load_dword s20, s[0:3], s9
  .set k, 0
  .rept 4
  v_mov_b32 v[16+k], 0
  .set k, k + 1
  .endr
  buffer_load_dwordx4 v[12:15], v1, s[0:3], s8 offen glc
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_mov_b32 v2, s20
  buffer_store_dwordx4 v[16:19], v1, s[0:3], s8 offen
.endif
.ifdef ADD
  v_mul_f32 v2, s10, v2
  .set k, 0
  .rept 4
  v_cvt_f32_i32 v[12+k], v[12+k]
  v_mac_f32 v[4+k], v[12+k], v2
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s4 offen
  s_waitcnt expcnt(0)
.endif
.ifdef GATE
  v_mul_f32 v3, s11, v2
  v_mul_f32 v2, s10, v2
  buffer_store_dwordx4 v[16:19], v1, s[0:3], s4 offen
  .set k, 0
  .rept 4
  .ifdef SILU
  v_cvt_f32_i32 v[4+k], v[4+k]
  v_cvt_f32_i32 v[12+k], v[12+k]
  v_mul_f32 v[4+k], v[4+k], v2
  v_mul_f32 v[12+k], v[12+k], v3
  v_mul_f32 v20, 0xbfb8aa3b, v[4+k] // -log2(e) * gate
  v_exp_f32 v20, v20
  v_add_f32 v20, 1.0, v20
  v_rcp_f32 v20, v20
  v_mul_f32 v[4+k], v[4+k], v20
  v_mul_f32 v[4+k], v[4+k], v[12+k]
  .else
  v_cvt_f32_i32 v[4+k], v[4+k]
  v_cvt_f32_i32 v[12+k], v[12+k]
  v_max_f32 v[4+k], 0, v[4+k]
  v_mul_f32 v[4+k], v[4+k], v2
  v_mul_f32 v[4+k], v[4+k], v[4+k]
  v_mul_f32 v[12+k], v[12+k], v3
  v_mul_f32 v[4+k], v[4+k], v[12+k]
  .endif
  .set k, k + 1
  .endr
.endif
  v_mov_b32 v2, 0
  v_mov_b32 v3, 0
.ifndef FUSED
  s_waitcnt vmcnt(0)
.endif
  .set k, 0
  .rept 4
.ifndef NONORM
  v_mac_f32 v2, v[4+k], v[4+k]
  v_mul_f32 v[4+k], v[4+k], v[8+k]
.endif
  v_max_f32 v3, v3, |v[4+k]|
  .set k, k + 1
  .endr
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s6 offen
  s_mov_b32 m0, -1
  .irp m, 1, 2, 4, 8, 16
.ifndef NONORM
  ds_swizzle_b32 v12, v2 offset:0x1f+\m*1024
.endif
  ds_swizzle_b32 v13, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
.ifndef NONORM
  v_add_f32 v2, v2, v12
.endif
  v_max_f32 v3, v3, v13
  .endr
.ifndef NONORM
  v_readlane_b32 s18, v2, 32
.endif
  v_readlane_b32 s19, v3, 32
  s_mov_b64 exec, 1
.ifndef NONORM
  v_add_f32 v2, s18, v2
.endif
  v_max_f32 v3, s19, v3
.ifndef NONORM
  s_lshl_b32 s14, s13, 2
  v_mov_b32 v1, s14
  buffer_store_dword v2, v1, s[0:3], s7 offen
.endif
  buffer_atomic_umax v3, off, s[0:3], s7 offset:128
  s_endpgm
