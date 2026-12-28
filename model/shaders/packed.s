// Matrix times vector with BITS-bit unsigned weights (4 or 2), two rows in one multiply.
// A thread does 2 rows. A dword holds 16/BITS columns: the first row in its low half, the second in
// its high half. Weight pair * x gives two products 16 bits apart, which add up without touching:
// 16 columns of 15 * 255 or 64 columns of 3 * 255 stay under 65,536.
// User data: s[0:3] weights, s[4:7] output, s[8:9] address of x (one 32-bit value 0..255 a column),
// s10 = columns / 64. s11 = group number, v0 = thread 0..63.
  .set PER, 16 / BITS             // columns in a dword
  .set DWORDS, 64 / PER           // dwords a thread reads for 64 columns
  .set FLUSH, 4 + (4 - BITS) * 2  // dwords between flushes: 4 or 8

  s_mul_i32 s12, s10, s11
  s_mul_i32 s12, s12, DWORDS * 256
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s12, v1
  s_mov_b32 s13, ((1 << BITS) - 1) * 0x10001
  v_mov_b32 v20, 0
  v_mov_b32 v21, 0
  v_mov_b32 v22, 0
loop:
  s_load_dwordx16 s[16:31], s[8:9], 0
  s_load_dwordx16 s[32:47], s[8:9], 16
  s_load_dwordx16 s[48:63], s[8:9], 32
  s_load_dwordx16 s[64:79], s[8:9], 48
  .set d, 0
  .rept DWORDS / 4
  buffer_load_dwordx4 v[4+d:7+d], v1, s[0:3], 0 offen offset:d*256
  .set d, d + 4
  .endr
  s_add_u32 s8, s8, 256
  s_addc_u32 s9, s9, 0
  v_add_i32 v1, vcc, DWORDS * 256, v1
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  .set d, 0
  .rept DWORDS
    .set k, 0
    .rept PER
      .if k == 0
  v_and_b32 v23, s13, v[4+d]
      .else
  v_lshrrev_b32 v23, k * BITS, v[4+d]
  v_and_b32 v23, s13, v23
      .endif
  v_mad_u32_u24 v22, v23, s[16+d*PER+k], v22
      .set k, k + 1
    .endr
    .set d, d + 1
    .if d % FLUSH == 0
  v_and_b32 v23, 0xffff, v22
  v_add_i32 v20, vcc, v23, v20
  v_lshrrev_b32 v23, 16, v22
  v_add_i32 v21, vcc, v23, v21
  v_mov_b32 v22, 0
    .endif
  .endr
  s_sub_u32 s10, s10, 1
  s_cmp_lg_u32 s10, 0
  s_cbranch_scc1 loop
  s_lshl_b32 s11, s11, 6
  v_add_i32 v0, vcc, s11, v0
  v_lshlrev_b32 v0, 3, v0
  buffer_store_dwordx2 v[20:21], v0, s[4:7], 0 offen
  s_endpgm
