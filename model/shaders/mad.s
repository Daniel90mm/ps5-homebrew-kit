// Peak float math: 256 rounds of 64 multiply-adds a thread, 32,768 operations.
// User data: s[0:3] output buffer. s4 = group number, v0 = thread 0..63.
  v_cvt_f32_u32 v1, v0
  .irp r, 2,3,4,5,6,7,8,9
  v_mov_b32 v\r, v1
  .endr
  v_mov_b32 v10, 0x3f000000
  s_movk_i32 s5, 256
loop:
  .rept 8
  .irp r, 2,3,4,5,6,7,8,9
  v_mad_f32 v\r, v\r, v10, v1
  .endr
  .endr
  s_sub_u32 s5, s5, 1
  s_cmp_lg_u32 s5, 0
  s_cbranch_scc1 loop
  .irp r, 3,4,5,6,7,8,9
  v_add_f32 v2, v\r, v2
  .endr
  s_lshl_b32 s4, s4, 6
  v_add_i32 v0, vcc, s4, v0
  v_lshlrev_b32 v0, 2, v0
  buffer_store_dword v2, v0, s[0:3], 0 offen
  s_endpgm
