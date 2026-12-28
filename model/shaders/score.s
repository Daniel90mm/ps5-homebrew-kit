// Score the tokens that bound.s left against the final vector; keep the best.
// All 64 threads cooperate on each passing candidate token using the row-major table (5,120 B/token)
// made by transpose.s, so every 64-thread load reads 1,024 contiguous bytes (100% coalesced).
// 40 VGPRs, 24 SGPRs.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = row-major token table, s5 = final vector, s6 = best so far: 8 bytes (token id, sortable score).
// s7 = highest possible score of each token, s8 = the score it must reach (see bound.s).
// s9 = group number, v0 = thread 0..63.
  s_lshl_b32 s10, s9, 6
  v_add_i32 v6, vcc, s10, v0       // token index
  v_lshlrev_b32 v1, 2, v6
  buffer_load_dword v2, v1, s[0:3], s7 offen glc
  s_buffer_load_dword s10, s[0:3], s8
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  s_cmp_eq_u32 s10, 0             // no token is surely above 0: the best one may be below it, so score all
  s_cselect_b32 s10, 0xff800000, s10
  v_cmp_le_f32 s[14:15], s10, v2   // 64-bit mask of passing tokens in this group
  s_or_b64 s[14:15], s[14:15], 0
  s_cbranch_scc0 done
  s_mov_b32 s11, 0xffff0000
  s_mov_b32 m0, -1
  v_lshlrev_b32 v1, 4, v0          // v0 * 16 (contiguous 1,024 bytes per load)
  v_lshlrev_b32 v2, 5, v0          // v0 * 32 (8 floats in final)
cand_loop:
  s_ff1_i32_b64 s12, s[14:15]
  s_lshl_b64 s[16:17], 1, s12
  s_xor_b64 s[14:15], s[14:15], s[16:17]
  s_lshl_b32 s13, s9, 6
  s_add_u32 s13, s13, s12
  s_mul_i32 s18, s13, 5120
  s_add_u32 s18, s4, s18
  .set k, 0
  .rept 4
  buffer_load_dwordx4 v[8+k*4:11+k*4], v1, s[0:3], s18 offen offset:k*1024
  .set k, k + 1
  .endr
  s_add_u32 s19, s18, 4096
  buffer_load_dwordx4 v[24:27], v1, s[0:3], s19 offen
  buffer_load_dwordx4 v[28:31], v2, s[0:3], s5 offen
  buffer_load_dwordx4 v[32:35], v2, s[0:3], s5 offen offset:16
  v_mov_b32 v4, 0
  s_waitcnt vmcnt(0)
  .set k, 0
  .rept 5
    .if k > 0
  s_add_u32 s18, s5, k * 2048
  buffer_load_dwordx4 v[28:31], v2, s[0:3], s18 offen
  buffer_load_dwordx4 v[32:35], v2, s[0:3], s18 offen offset:16
  s_waitcnt vmcnt(0)
    .endif
    .set j, 0
    .rept 4
  v_lshlrev_b32 v3, 16, v[8+k*4+j]
  v_mac_f32 v4, v[28+j*2], v3
  v_and_b32 v3, s11, v[8+k*4+j]
  v_mac_f32 v4, v[29+j*2], v3
    .set j, j + 1
    .endr
  .set k, k + 1
  .endr
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v3, v4 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v4, v4, v3
  .endr
  v_readlane_b32 s18, v4, 32
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  v_add_f32 v4, s18, v4
  v_ashrrev_i32 v5, 31, v4         // a number that sorts like the float
  v_or_b32 v5, 0x80000000, v5
  v_xor_b32 v7, v5, v4
  v_mov_b32 v6, s13
  buffer_atomic_umax_x2 v[6:7], off, s[0:3], s6
  s_mov_b64 exec, s[16:17]
  s_or_b64 s[14:15], s[14:15], 0
  s_cbranch_scc1 cand_loop
done:
  s_endpgm
