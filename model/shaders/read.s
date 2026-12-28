// Reads 64 KB a group, 1 KB a thread, and stores the XOR of everything a thread read.
// User data: s[0:3] input, s[4:7] output. s8 = group number, v0 = thread 0..63.
  s_lshl_b32 s9, s8, 16
  v_lshlrev_b32 v1, 4, v0
  v_add_i32 v1, vcc, s9, v1
  v_mov_b32 v2, 0
  s_mov_b32 s10, 16
loop:
  buffer_load_dwordx4 v[4:7], v1, s[0:3], 0 offen
  buffer_load_dwordx4 v[8:11], v1, s[0:3], 0 offen offset:1024
  buffer_load_dwordx4 v[12:15], v1, s[0:3], 0 offen offset:2048
  buffer_load_dwordx4 v[16:19], v1, s[0:3], 0 offen offset:3072
  v_add_i32 v1, vcc, 0x1000, v1
  s_waitcnt vmcnt(0)
  .irp r, 4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19
  v_xor_b32 v2, v\r, v2
  .endr
  s_sub_u32 s10, s10, 1
  s_cmp_lg_u32 s10, 0
  s_cbranch_scc1 loop
  s_lshl_b32 s8, s8, 6
  v_add_i32 v0, vcc, s8, v0
  v_lshlrev_b32 v0, 2, v0
  buffer_store_dword v2, v0, s[4:7], 0 offen
  s_endpgm
