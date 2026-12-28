// Local memory: 64 threads read together, thread n at n * stride. Times the clashes on its banks.
// s[0:3] = output, s4 = rounds of 64 reads, s5 = stride in bytes. v0 = thread 0..63.
  s_mov_b32 m0, -1
  v_mul_lo_u32 v1, v0, s5
  v_and_b32 v1, 0x7ffc, v1
  v_lshlrev_b32 v3, 2, v0
  ds_write_b32 v1, v1
again:
  .rept 64
  ds_read_b32 v2, v1
  .endr
  s_waitcnt lgkmcnt(0)
  s_sub_u32 s4, s4, 1
  s_cmp_lg_u32 s4, 0
  s_cbranch_scc1 again
  buffer_store_dword v2, v3, s[0:3], 0 offen
  s_endpgm
