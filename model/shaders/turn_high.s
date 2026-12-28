// The second half of the 4,096-point Hadamard turn that turn_low.inc began, strides 256 to 2,048, and the turned
// vector's largest |value|. Group x = block * 4 + w (12,288 values are 3 blocks), group y = vector k. Thread c
// holds values 256a + 64w + c, a = 0..15, so all sums are among its registers.
// Without MEET the values go back to where they came from and the largest to the slot (atomic max at + 128, as
// hadamard.s), for pack.s after it.
// With MEET the vector's WAVES waves tell each other their largest value through memory (slot + 192, which must be
// zero before) and then write the bit planes of round(value * TOP / largest) themselves, the bytes pack.s writes:
// column c in bit c % 32 of word c / 32, 8 dwords a word. 32 threads turn their 32 x 32 bits by swizzles.
// Wave 0 writes the largest to the slot and zeroes the next turn's slots.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = values (vector k at + k * STRIDE), s5 = slots of this
// turn (+ k * 512), and with MEET s6 = planes (+ k * 32,768), s7 = slots of the next turn. The group follows.
// Symbols: STRIDE, MEET, WAVES, TOP. 44 VGPRs, 24 SGPRs.
.ifndef TOP
  .set TOP, 0x427c0000
.endif
.ifdef MEET
  .set GROUP, 8
.else
  .set GROUP, 6
.endif
  s_mov_b32 m0, -1
  s_mov_b32 s10, s[GROUP]
  s_mov_b32 s11, s[GROUP+1]
  s_mul_i32 s12, s11, STRIDE
  s_add_u32 s4, s4, s12
  s_lshl_b32 s12, s11, 9
  s_add_u32 s5, s5, s12
  s_lshr_b32 s13, s10, 2                  // block
  s_and_b32 s14, s10, 3                   // w
  s_lshl_b32 s12, s13, 14
  s_add_u32 s4, s4, s12
  s_lshl_b32 s12, s14, 8
  s_add_u32 s4, s4, s12
  v_lshlrev_b32 v1, 2, v0
  .set a, 0
  .rept 4
  s_add_u32 s[16+a], s4, a * 4096
  .set a, a + 1
  .endr
  .set a, 0
  .rept 16
  buffer_load_dword v[8+a], v1, s[0:3], s[16+a/4] offen offset:(a%4)*1024 glc
  .set a, a + 1
  .endr
  s_waitcnt vmcnt(0)
  .irp d, 1, 2, 4, 8
    .set i, 0
    .rept 16
      .if (i & \d) == 0
  v_sub_f32 v2, v[8+i], v[8+i+\d]
  v_add_f32 v[8+i], v[8+i], v[8+i+\d]
  v_mov_b32 v[8+i+\d], v2
      .endif
    .set i, i + 1
    .endr
  .endr
  v_mov_b32 v4, 0
  .set a, 0
  .rept 16
.ifndef MEET
  buffer_store_dword v[8+a], v1, s[0:3], s[16+a/4] offen offset:(a%4)*1024
.endif
  v_max_f32 v4, v4, |v[8+a]|
  .set a, a + 1
  .endr
.macro largest reg                        // of all threads, to thread 0
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v5, \reg offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_f32 \reg, \reg, v5
  .endr
  v_readlane_b32 s12, \reg, 32
  v_max_f32 \reg, s12, \reg
.endm
  largest v4
.ifndef MEET
  s_mov_b64 exec, 1
  buffer_atomic_umax v4, off, s[0:3], s5 offset:128
  s_endpgm
.else
  v_max_f32 v4, 0x0da24260, v4            // 1e-30: never the zero that means "not there yet"
  s_lshl_b32 s12, s10, 2
  s_add_u32 s12, s12, s5
  s_mov_b64 s[20:21], exec
  s_mov_b64 exec, 1
  buffer_store_dword v4, off, s[0:3], s12 offset:192 glc
  s_mov_b64 exec, s[20:21]
// For the turn of the bits: v28.. = how far thread t rotates its partner's word, v33.. = which bits it keeps.
  .irp b, 0, 1, 2, 3, 4
  v_and_b32 v[28+\b], 1<<\b, v0
  v_lshlrev_b32 v[28+\b], 1, v[28+\b]
  v_subrev_i32 v[28+\b], vcc, 1<<\b, v[28+\b]
  v_bfe_i32 v[33+\b], v0, \b, 1
  .endr
  v_xor_b32 v33, 0x55555555, v33
  v_xor_b32 v34, 0x33333333, v34
  v_xor_b32 v35, 0x0f0f0f0f, v35
  v_xor_b32 v36, 0x00ff00ff, v36
  v_xor_b32 v37, 0x0000ffff, v37
  v_min_u32 v6, WAVES-1, v0
  v_lshlrev_b32 v6, 2, v6
  s_movk_i32 s14, 4000                    // tries; without the limit a mistake would freeze the console
others:
  buffer_load_dword v7, v6, s[0:3], s5 offen offset:192 glc
  s_waitcnt vmcnt(0)
  v_cmp_eq_u32 vcc, 0, v7
  s_or_b32 s15, vcc_lo, vcc_hi
  s_cbranch_scc0 all_there
  s_sub_u32 s14, s14, 1
  s_cmp_lg_u32 s14, 0
  s_cbranch_scc1 others
  v_mov_b32 v7, 0x7fc00000                // a wave is missing: no number, so that nobody takes the answer for right
all_there:
  largest v7
  v_readlane_b32 s15, v7, 0
  v_mov_b32 v3, s15
  v_rcp_f32 v5, v3
  v_mul_f32 v5, TOP, v5
  .set a, 0
  .rept 16
  v_mul_f32 v[8+a], v[8+a], v5
  v_rndne_f32 v[8+a], v[8+a]
  v_cvt_i32_f32 v[8+a], v[8+a]
  .set a, a + 1
  .endr
  s_movk_i32 s13, 256
  .set j, 0
  .rept 4                                 // 4 whole numbers to 4 bytes: add 128 to each so none borrows, take it off
  v_mad_i32_i24 v[24+j], v[11+4*j], s13, v[10+4*j]
  v_mad_i32_i24 v[24+j], v[24+j], s13, v[9+4*j]
  v_mad_i32_i24 v[24+j], v[24+j], s13, v[8+4*j]
  v_add_i32 v[24+j], vcc, 0x80808080, v[24+j]
  v_xor_b32 v[24+j], 0x80808080, v[24+j]
  .set j, j + 1
  .endr
  .irp b, 4, 3, 2, 1, 0                   // bit r of thread c's word to bit c of thread r's
    .set j, 0
    .rept 4
  ds_swizzle_b32 v[38+j], v[24+j] offset:0x1f+(1<<\b)*1024
    .set j, j + 1
    .endr
  s_waitcnt lgkmcnt(0)
    .set j, 0
    .rept 4
  v_alignbit_b32 v[38+j], v[38+j], v[38+j], v[28+\b]
  v_bfi_b32 v[24+j], v[33+\b], v[24+j], v[38+j]
    .set j, j + 1
    .endr
  .endr
// Thread r of half h has bit r % 8 of values a = 4j + r / 8: dword r % 8 of word 8a + 2w + h.
  v_and_b32 v1, 7, v0
  v_lshlrev_b32 v1, 2, v1
  v_bfe_u32 v2, v0, 3, 2
  v_lshlrev_b32 v2, 8, v2
  v_add_i32 v1, vcc, v1, v2
  v_lshrrev_b32 v2, 5, v0
  v_lshlrev_b32 v2, 5, v2
  v_add_i32 v1, vcc, v1, v2
  s_lshl_b32 s12, s11, 15
  s_add_u32 s6, s6, s12
  s_lshr_b32 s12, s10, 2
  s_lshl_b32 s12, s12, 12                 // a block is 4,096 bytes of planes
  s_add_u32 s6, s6, s12
  s_and_b32 s12, s10, 3
  s_lshl_b32 s12, s12, 6
  s_add_u32 s6, s6, s12
  .set j, 0
  .rept 4
  buffer_store_dword v[24+j], v1, s[0:3], s6 offen offset:j*1024
  .set j, j + 1
  .endr
  s_cmp_eq_u32 s10, 0
  s_cbranch_scc0 done
  s_lshl_b32 s12, s11, 9
  s_add_u32 s7, s7, s12
  v_lshlrev_b32 v1, 2, v0
  v_mov_b32 v2, 0
  buffer_store_dword v2, v1, s[0:3], s7 offen
  s_mov_b64 exec, 1
  buffer_store_dword v3, off, s[0:3], s5 offset:128
done:
  s_endpgm
.endif
