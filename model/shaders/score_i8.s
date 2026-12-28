// Exact cooperative INT8 scorer for Falcon3 candidates passing lmhead_2b.s.
// All 64 threads cooperate on each passing token using row-major lmhead_rm [VOCAB, WIDTH] int8
// (made by prep_lmhead.s), so every load reads 1,024 contiguous bytes (100% coalesced).
// Symbol: CHUNKS (WIDTH // 1024: 3 for 10B, 2 for 1B). 40 VGPRs, 24 SGPRs.
// User data: s[0:3] = GPU memory; remaining are byte offsets into it.
// s4 = lmhead_rm, s5 = final, s6 = best (8 B: token id, sortable score),
// s7 = highest, s8 = limit, s9 = lmhead_scales. s10 = group_x, v0 = thread 0..63.
  s_lshl_b32 s11, s10, 6
  v_add_i32 v6, vcc, s11, v0       // token id
  v_lshlrev_b32 v1, 2, v6
  buffer_load_dword v2, v1, s[0:3], s7 offen glc
  s_buffer_load_dword s11, s[0:3], s8
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  s_cmp_eq_u32 s11, 0             // no token is surely above 0: the best one may be below it, so score all
  s_cselect_b32 s11, 0xff800000, s11
  v_cmp_le_f32 s[14:15], s11, v2   // 64-bit mask of passing tokens in this group
  s_or_b64 s[14:15], s[14:15], 0
  s_cbranch_scc0 done
  s_mov_b32 m0, -1
  v_lshlrev_b32 v1, 4, v0          // v0 * 16 (1,024 contiguous int8 bytes)
  v_lshlrev_b32 v2, 6, v0          // v0 * 64 (16 floats in final)
cand_loop:
  s_ff1_i32_b64 s12, s[14:15]
  s_lshl_b64 s[16:17], 1, s12
  s_xor_b64 s[14:15], s[14:15], s[16:17]
  s_lshl_b32 s13, s10, 6
  s_add_u32 s13, s13, s12          // candidate token id
  s_mov_b32 s18, CHUNKS * 1024
  s_mul_i32 s18, s13, s18
  s_add_u32 s18, s4, s18
  .set c, 0
  .rept CHUNKS
  buffer_load_dwordx4 v[8+c*4:11+c*4], v1, s[0:3], s18 offen offset:c*1024
    .set c, c + 1
  .endr
  s_lshl_b32 s19, s13, 2
  s_add_u32 s19, s9, s19
  s_buffer_load_dword s19, s[0:3], s19
  v_mov_b32 v4, 0
  .set c, 0
  .rept CHUNKS
  s_add_u32 s18, s5, c * 4096
  buffer_load_dwordx4 v[20:23], v2, s[0:3], s18 offen
  buffer_load_dwordx4 v[24:27], v2, s[0:3], s18 offen offset:16
  buffer_load_dwordx4 v[28:31], v2, s[0:3], s18 offen offset:32
  buffer_load_dwordx4 v[32:35], v2, s[0:3], s18 offen offset:48
  s_waitcnt vmcnt(0)
    .set j, 0
    .rept 4
      .set b, 0
      .rept 4
  v_bfe_i32 v3, v[8+c*4+j], b*8, 8
  v_cvt_f32_i32 v3, v3
  v_mac_f32 v4, v[20+j*4+b], v3
        .set b, b + 1
      .endr
      .set j, j + 1
    .endr
    .set c, c + 1
  .endr
  s_waitcnt lgkmcnt(0)
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v3, v4 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v4, v4, v3
  .endr
  v_readlane_b32 s18, v4, 32
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  v_add_f32 v4, s18, v4
  v_mul_f32 v4, s19, v4            // apply lmhead_scales[tok]
  v_ashrrev_i32 v5, 31, v4         // sortable uint32
  v_or_b32 v5, 0x80000000, v5
  v_xor_b32 v7, v5, v4
  v_mov_b32 v6, s13
  buffer_atomic_umax_x2 v[6:7], off, s[0:3], s6
  s_mov_b64 exec, s[16:17]
  s_or_b64 s[14:15], s[14:15], 0
  s_cbranch_scc1 cand_loop
done:
  s_endpgm
