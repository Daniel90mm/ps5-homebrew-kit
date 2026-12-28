// n-gram guess: the most recent earlier place j where the last 3 (else 2, else 1) tokens up to p appeared;
// guess what followed it. Without TAKE: CONTEXT // 64 groups of 64 threads, one place j a thread, atomic max of
// (length << 16 | j) into "match". With TAKE (one group, one thread): tokens[p + k] = tokens[j + k], or tokens[p]
// without a match, and clear "match". Symbols: LANES, TAKE. 8 VGPRs, 32 SGPRs.
// User data: s[0:3] = all GPU memory; s4 = tokens, s5 = position, s6 = match (byte offsets). s7 = group_x.
  s_buffer_load_dword s10, s[0:3], s5      // p
.ifdef TAKE
  buffer_load_dword v1, off, s[0:3], s6 glc
  s_mov_b64 exec, 1
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_readfirstlane_b32 s11, v1              // match
  v_mov_b32 v2, 0
  buffer_store_dword v2, off, s[0:3], s6
  s_and_b32 s12, s11, 0xffff               // j
  .set k, 1
  .rept LANES - 1
  s_add_u32 s13, s12, k
  s_cmp_eq_u32 s11, 0
  s_cselect_b32 s13, s10, s13
  s_lshl_b32 s13, s13, 2
  s_add_u32 s13, s13, s4
  buffer_load_dword v[2+k], off, s[0:3], s13 glc
    .set k, k + 1
  .endr
  s_waitcnt vmcnt(0)
  s_lshl_b32 s14, s10, 2
  s_add_u32 s14, s14, s4                   // &tokens[p]
  .set k, 1
  .rept LANES - 1
  buffer_store_dword v[2+k], off, s[0:3], s14 offset:k*4
    .set k, k + 1
  .endr
.else
  s_waitcnt lgkmcnt(0)
  s_lshl_b32 s11, s10, 2
  s_add_u32 s11, s11, s4
  s_sub_u32 s11, s11, 8                    // &tokens[p - 2]; the guards below drop what lies before tokens[0]
  s_buffer_load_dword s12, s[0:3], s11     // tokens[p - 2]
  s_add_u32 s13, s11, 4
  s_buffer_load_dword s13, s[0:3], s13     // tokens[p - 1]
  s_add_u32 s14, s11, 8
  s_buffer_load_dword s14, s[0:3], s14     // tokens[p]
  s_lshl_b32 s15, s7, 6
  v_add_i32 v1, vcc, s15, v0               // j
  v_lshlrev_b32 v2, 2, v1
  s_sub_u32 s16, s4, 8
  buffer_load_dword v3, v2, s[0:3], s16 offen glc            // tokens[j - 2]
  buffer_load_dword v4, v2, s[0:3], s16 offen offset:4 glc   // tokens[j - 1]
  buffer_load_dword v5, v2, s[0:3], s16 offen offset:8 glc   // tokens[j]
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_cmp_gt_u32 vcc, s10, v1                // j < p
  v_cmp_eq_u32 s[18:19], s14, v5
  s_and_b64 s[18:19], s[18:19], vcc        // a match of at least 1
  v_cmp_eq_u32 s[20:21], s13, v4
  v_cmp_le_u32 vcc, 1, v1
  s_and_b64 s[20:21], s[20:21], vcc        // of 2
  v_cndmask_b32 v6, 1, 2, s[20:21]
  v_cmp_eq_u32 s[22:23], s12, v3
  v_cmp_le_u32 vcc, 2, v1
  s_and_b64 s[22:23], s[22:23], vcc
  s_and_b64 s[22:23], s[22:23], s[20:21]   // of 3
  v_cndmask_b32 v6, v6, 3, s[22:23]
  v_lshlrev_b32 v6, 16, v6
  v_or_b32 v6, v6, v1
  s_and_saveexec_b64 s[20:21], s[18:19]
  buffer_atomic_umax v6, off, s[0:3], s6
.endif
  s_endpgm
