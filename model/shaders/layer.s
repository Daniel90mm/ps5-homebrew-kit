// Ternary matrix times vector as a real layer needs it: the group builds its own tables from x.
// A byte holds five weights: b = w0 + 3 w1 + 9 w2 + 27 w3 + 81 w4, each 0..2 for -1..1.
// A group builds 64 tables (320 columns) in local memory, does some rows, and adds its part of each
// row to the output. Matrix: blocks of 320 columns; a block holds 64 bytes for each row.
// Each wave builds 8 tables, and its threads write neighbouring entries: they then hit all 32 banks
// of local memory. One thread a table made all 64 threads wait for the same bank (7 times slower).
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = weights, s5 = output (zeroed), s6 = x (32-bit, one a column), s7 = rounds of 512 rows a group,
// s8 = groups a block. s9 = block, s10 = part of its rows, v0 = thread 0..511.
  s_mov_b32 m0, -1
  v_lshrrev_b32 v3, 6, v0
  v_readfirstlane_b32 s15, v3      // wave 0..7
  s_mul_i32 s17, s9, 1280
  s_add_u32 s17, s17, s6
  s_mul_i32 s18, s15, 160
  s_add_u32 s17, s17, s18
  s_add_u32 s18, s17, 64
  s_add_u32 s19, s17, 128
  s_buffer_load_dwordx16 s[40:55], s[0:3], s17
  s_buffer_load_dwordx16 s[56:71], s[0:3], s18
  s_buffer_load_dwordx8 s[72:79], s[0:3], s19
  v_and_b32 v1, 63, v0
  s_lshl_b32 s15, s15, 12
  v_lshlrev_b32 v2, 1, v1
  v_add_i32 v2, vcc, s15, v2
  s_waitcnt lgkmcnt(0)
  .set j, 0
  .rept 4                          // entries 64 j + thread: split b into its five weights
  v_add_i32 v3, vcc, j * 64, v1
    .set k, 0
    .rept 5
  v_mul_u32_u24 v5, 171, v3
  v_lshrrev_b32 v5, 9, v5          // b / 3, right for b < 256
  v_mad_i32_i24 v4, v5, -3, v3
  v_add_i32 v[6+k], vcc, -1, v4
  v_mov_b32 v3, v5
      .set k, k + 1
    .endr
    .set t, 0
    .rept 8
  v_mul_i32_i24 v11, s[40+t*5], v6
      .set k, 1
      .rept 4
  v_mad_i32_i24 v11, v[6+k], s[40+t*5+k], v11
      .set k, k + 1
      .endr
  ds_write_b16 v2, v11 offset:t*512+j*128
      .set t, t + 1
    .endr
    .set j, j + 1
  .endr
  s_waitcnt lgkmcnt(0)
  s_barrier

  s_mul_i32 s16, s9, s8
  s_add_u32 s16, s16, s10
  s_mul_i32 s16, s16, s7
  s_lshl_b32 s16, s16, 15          // bytes of weights before this group
  v_lshlrev_b32 v1, 6, v0
  v_add_i32 v1, vcc, s16, v1
  s_mul_i32 s17, s10, s7
  s_lshl_b32 s17, s17, 11          // bytes of output before this group's rows
  v_lshlrev_b32 v2, 2, v0
  v_add_i32 v2, vcc, s17, v2
  s_movk_i32 s16, 0x1fe
round:
  .set d, 0
  .rept 4
  buffer_load_dwordx4 v[4+d:7+d], v1, s[0:3], s4 offen offset:d*4
  .set d, d + 4
  .endr
  v_mov_b32 v20, 0
  v_add_i32 v1, vcc, 0x8000, v1
  s_waitcnt vmcnt(0)
  .set t, 0
  .rept 4
    .set n, 0
    .rept 16
      .if n % 4 == 0
  v_lshlrev_b32 v[24+n], 1, v[4+t/4]
      .else
  v_lshrrev_b32 v[24+n], (n % 4) * 8 - 1, v[4+t/4]
      .endif
  v_and_b32 v[24+n], s16, v[24+n]
  ds_read_i16 v[24+n], v[24+n] offset:t*512
      .set n, n + 1
      .set t, t + 1
    .endr
  s_waitcnt lgkmcnt(0)
    .set n, 0
    .rept 16
  v_add_i32 v20, vcc, v[24+n], v20
      .set n, n + 1
    .endr
  .endr
  buffer_atomic_add v20, v2, s[0:3], s5 offen
  s_waitcnt expcnt(0)
  v_add_i32 v2, vcc, 0x800, v2
  s_sub_u32 s7, s7, 1
  s_cmp_lg_u32 s7, 0
  s_cbranch_scc1 round
  s_endpgm
