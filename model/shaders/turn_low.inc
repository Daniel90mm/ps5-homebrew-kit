// The first half of the 4,096-point Hadamard turn, strides 1 to 128, for the shader that makes its input;
// turn_high.s is the second half. Together they add in hadamard.s's order, so the sums are the same bit for bit.
// A wave holds 512 values: each 32 threads one block of 256, thread l of them values 8l .. 8l + 7 in v8..v15.
// Strides 1 to 4 are among a thread's registers, 8 to 128 among the threads (swizzle). No local memory is used.
// low_half signs, out: v[8:15] * signs / 64, turned, to out. Both are SGPRs with byte offsets (16,384 a block);
// v1 = the thread's place in the vector in bytes. Changes v2, v[8:28]. m0 must be -1.
.macro low_half signs, out
  buffer_load_dwordx4 v[16:19], v1, s[0:3], \signs offen
  buffer_load_dwordx4 v[20:23], v1, s[0:3], \signs offen offset:16
  .irp b, 0, 1, 2, 3, 4                   // 1 or -1: is the thread the first or the second of its pair
  v_bfe_u32 v[24+\b], v0, \b, 1
  v_cvt_f32_u32 v[24+\b], v[24+\b]
  v_mad_f32 v[24+\b], v[24+\b], -2.0, 1.0
  .endr
  s_waitcnt vmcnt(0) & expcnt(0)
  .set i, 0
  .rept 8
  v_mul_f32 v[8+i], v[8+i], v[16+i]
  v_mul_f32 v[8+i], 0x3c800000, v[8+i]    // 1/64
  .set i, i + 1
  .endr
  .irp d, 1, 2, 4
    .set i, 0
    .rept 8
      .if (i & \d) == 0
  v_sub_f32 v2, v[8+i], v[8+i+\d]
  v_add_f32 v[8+i], v[8+i], v[8+i+\d]
  v_mov_b32 v[8+i+\d], v2
      .endif
    .set i, i + 1
    .endr
  .endr
  .set from, 8
  .irp b, 0, 1, 2, 3, 4                   // other + own, or other - own
    .set i, 0
    .rept 8
  ds_swizzle_b32 v[24-from+i], v[from+i] offset:0x1f+(1<<\b)*1024
    .set i, i + 1
    .endr
  s_waitcnt lgkmcnt(0)
    .set i, 0
    .rept 8
  v_mac_f32 v[24-from+i], v[from+i], v[24+\b]
    .set i, i + 1
    .endr
    .set from, 24 - from
  .endr
  buffer_store_dwordx4 v[from:from+3], v1, s[0:3], \out offen
  buffer_store_dwordx4 v[from+4:from+7], v1, s[0:3], \out offen offset:16
.endm

// A thread's 8 sums of sliced_group.s's 3 segments (parts of 4 * ROWS bytes), added in hsum.s's order.
// load_parts base, into: asks for 24 values, v[into:into+23]. Changes base. After the wait, add_parts into.
.macro load_parts base, into, rows
  .set j, 0
  .rept 3
  buffer_load_dwordx4 v[\into+j*8:\into+j*8+3], v1, s[0:3], \base offen glc
  buffer_load_dwordx4 v[\into+j*8+4:\into+j*8+7], v1, s[0:3], \base offen offset:16 glc
  .set j, j + 1
    .if j < 3
  s_add_u32 \base, \base, \rows * 4
    .endif
  .endr
.endm
.macro add_parts into
  .set i, 0
  .rept 8
  v_add_f32 v[\into+i], v[\into+i], v[\into+8+i]
  v_add_f32 v[\into+i], v[\into+i], v[\into+16+i]
  .set i, i + 1
  .endr
.endm
