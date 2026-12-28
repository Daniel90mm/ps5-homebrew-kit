// RMS norm of a vector, then whole numbers -127..127 for a ternary layer, plus the factor to undo it.
// With FLOAT defined: only the norm. With PLANES: the whole numbers as bit planes for sliced.s.
// With ADD: first add a layer's sums to the vector (as add.s). With GATE: first make the vector from the
// gate and up sums, (gate, below 0 cut)^2 * up. Both clear the sums. LAST = threads with columns in the last loop.
// With LENGTH: adds the sum of the squared whole numbers to the value 4 bytes after s9 (or s12 with FUSED).
// With ALSO_FLOAT: also write the float RMS norm vector to s13 (used to fuse add + norm + last_quantize).
// One group of 512 threads; a thread does 4 values a loop.
// The vector and its norm weights are padded with zeros to LOOPS * 2048 values.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = vector, s5 = norm weights, s6 = output, s7 = factor output, s8 = 1 / count (float).
// ADD: s9 = sums, s10 = their factor, s11 = weight scale (float).
// GATE: s4 = gate sums, s9 = up sums, s10 = their factor, s11 and s12 = gate and up weight scale.
// FUSED + LENGTH + ALSO_FLOAT: s12 = limit, s13 = float norm output.
  s_mov_b32 m0, -1
  v_readfirstlane_b32 s21, v0
  v_lshlrev_b32 v2, 4, v0
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 load_done
      .endif
    .endif
  v_add_i32 v[40+i], vcc, i * 8192, v2
  buffer_load_dwordx4 v[8+i*8:11+i*8], v[40+i], s[0:3], s4 offen glc
  buffer_load_dwordx4 v[12+i*8:15+i*8], v[40+i], s[0:3], s5 offen
  .set i, i + 1
  .endr
load_done:
.ifdef FUSED
  s_buffer_load_dword s20, s[0:3], s10
  .set k, 0
  .rept 4
  v_mov_b32 v[44+k], 0
  .set k, k + 1
  .endr
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 fused_load_done
      .endif
    .endif
  buffer_load_dwordx4 v[64+i*4:67+i*4], v[40+i], s[0:3], s9 offen glc
  .set i, i + 1
  .endr
fused_load_done:
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_mov_b32 v2, s20
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 fused_clear_done
      .endif
    .endif
  buffer_store_dwordx4 v[44:47], v[40+i], s[0:3], s9 offen
  .set i, i + 1
  .endr
fused_clear_done:
.endif
.ifdef ADD
  v_mul_f32 v2, s11, v2
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 add_done
      .endif
    .endif
    .set k, 0
    .rept 4
  v_cvt_f32_i32 v[64+i*4+k], v[64+i*4+k]
  v_mac_f32 v[8+i*8+k], v[64+i*4+k], v2
    .set k, k + 1
    .endr
  buffer_store_dwordx4 v[8+i*8:11+i*8], v[40+i], s[0:3], s4 offen
  .set i, i + 1
  .endr
add_done:
  s_waitcnt expcnt(0)
.endif
.ifdef GATE
  v_mul_f32 v3, s12, v2
  v_mul_f32 v2, s11, v2
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 gate_done
      .endif
    .endif
  buffer_store_dwordx4 v[44:47], v[40+i], s[0:3], s4 offen
    .set k, 0
    .rept 4
  v_cvt_f32_i32 v[8+i*8+k], v[8+i*8+k]
  v_cvt_f32_i32 v[64+i*4+k], v[64+i*4+k]
  v_max_f32 v[8+i*8+k], 0, v[8+i*8+k]
  v_mul_f32 v[8+i*8+k], v[8+i*8+k], v2
  v_mul_f32 v[8+i*8+k], v[8+i*8+k], v[8+i*8+k]
  v_mul_f32 v[64+i*4+k], v[64+i*4+k], v3
  v_mul_f32 v[8+i*8+k], v[8+i*8+k], v[64+i*4+k]
    .set k, k + 1
    .endr
  .set i, i + 1
  .endr
gate_done:
.endif
  v_mov_b32 v4, 0
  v_mov_b32 v5, 0
.ifndef FUSED
  s_waitcnt vmcnt(0)
.endif
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 sum_done
      .endif
    .endif
    .set k, 0
    .rept 4
  v_mac_f32 v4, v[8+i*8+k], v[8+i*8+k]
  v_mul_f32 v[8+i*8+k], v[8+i*8+k], v[12+i*8+k]
  v_max_f32 v5, v5, |v[8+i*8+k]|
    .set k, k + 1
    .endr
  .set i, i + 1
  .endr
sum_done:
  // Each wave reduces itself with swizzles; then one thread a wave trades through local memory.
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v48, v4 offset:0x1f+\m*1024
  ds_swizzle_b32 v49, v5 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v4, v4, v48
  v_max_f32 v5, v5, v49
  .endr
  v_readlane_b32 s18, v4, 32
  v_readlane_b32 s19, v5, 32
  v_lshrrev_b32 v2, 6, v0
  v_lshlrev_b32 v2, 3, v2
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  v_add_f32 v4, s18, v4
  v_max_f32 v5, s19, v5
  ds_write_b64 v2, v[4:5]
  s_waitcnt lgkmcnt(0)
  s_barrier
  v_mov_b32 v2, 0
  .set k, 0
  .rept 8
  ds_read_b64 v[48+k*2:49+k*2], v2 offset:k*8
  .set k, k + 1
  .endr
  s_waitcnt lgkmcnt(0)
  .set k, 1
  .rept 7
  v_add_f32 v48, v48, v[48+k*2]
  v_max_f32 v49, v49, v[49+k*2]
  .set k, k + 1
  .endr
  v_readfirstlane_b32 s18, v48
  v_readfirstlane_b32 s19, v49
  s_mov_b64 exec, s[16:17]
  v_mov_b32 v4, s18
  v_mov_b32 v5, s19
  v_mul_f32 v6, s8, v4
  v_add_f32 v6, 0x3727c5ac, v6     // 1e-5
  v_rsq_f32 v6, v6                 // 1 / RMS
.ifdef FLOAT
  v_mov_b32 v7, v6
.else
  v_rcp_f32 v7, v5
  v_mul_f32 v7, 0x42fe0000, v7     // 127 / largest
.endif
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 planes_done
      .endif
    .endif
.ifdef ALSO_FLOAT
    .set k, 0
    .rept 4
  v_mul_f32 v[48+i*4+k], v[8+i*8+k], v6
    .set k, k + 1
    .endr
  buffer_store_dwordx4 v[48+i*4:51+i*4], v[40+i], s[0:3], s13 offen
.endif
    .set k, 0
    .rept 4
  v_mul_f32 v[8+i*8+k], v[8+i*8+k], v7
.ifndef FLOAT
  v_rndne_f32 v[8+i*8+k], v[8+i*8+k]
  v_cvt_i32_f32 v[8+i*8+k], v[8+i*8+k]
.endif
    .set k, k + 1
    .endr
.ifdef PLANES
  // Adding a number to itself moves its top bit to the carry mask: one bit of 64 columns, in one go.
  // That makes two words for sliced.s. Each loop uses its own data and address registers (v[56+i], v[60+i]).
    .set k, 0
    .rept 4
  v_lshlrev_b32 v[60+i], 24, v[8+i*8+k]
      .set b, 7
      .rept 8
  v_add_i32 v[60+i], vcc, v[60+i], v[60+i]
  v_writelane_b32 v[56+i], vcc_lo, k * 16 + b
  v_writelane_b32 v[56+i], vcc_hi, k * 16 + 8 + b
      .set b, b - 1
      .endr
    .set k, k + 1
    .endr
  v_lshlrev_b32 v[60+i], 2, v0
  v_add_i32 v[60+i], vcc, i * 2048, v[60+i]
  buffer_store_dword v[56+i], v[60+i], s[0:3], s6 offen
.else
  buffer_store_dwordx4 v[8+i*8:11+i*8], v[40+i], s[0:3], s6 offen
.endif
  .set i, i + 1
  .endr
planes_done:
.ifdef LENGTH
  s_waitcnt expcnt(0)
  v_mov_b32 v60, 0
  .set i, 0
  .rept LOOPS
    .ifdef LAST
      .if i == LOOPS - 1
  s_cmp_ge_u32 s21, LAST
  s_cbranch_scc1 length_done
      .endif
    .endif
    .set k, 0
    .rept 4
  v_mad_i32_i24 v60, v[8+i*8+k], v[8+i*8+k], v60
    .set k, k + 1
    .endr
  .set i, i + 1
  .endr
length_done:
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v61, v60 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_i32 v60, vcc, v60, v61
  .endr
  v_readlane_b32 s18, v60, 32
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  v_add_i32 v60, vcc, s18, v60
.ifdef FUSED
  buffer_atomic_add v60, off, s[0:3], s12 offset:4
.else
  buffer_atomic_add v60, off, s[0:3], s9 offset:4
.endif
  s_mov_b64 exec, s[16:17]
.endif
.ifndef FLOAT
  v_mul_f32 v5, v5, v6
  v_mul_f32 v5, 0x3c010204, v5     // 1 / 127
  v_cmp_eq_u32 vcc, 0, v0
  s_and_saveexec_b64 s[16:17], vcc
  buffer_store_dword v5, off, s[0:3], s7
.endif
  s_endpgm
