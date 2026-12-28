// End of a speculative pass. Lane k ran position p + k with the token tokens[p + k]; for k > 0 that was a guess.
// Count the right picks: the first one always, the next one while the pick before it equals the guess.
// Write the last right pick to tokens[p + n], move to position p + n, never past "end", and keep the final
// vector of position p + n - 1 at hook_final for the next guess. Then clear what next.s clears, for all lanes.
// State slots, for layers with a recurrent state: see state.s. "slot" moves on by n, modulo SLOTS.
// A right pick that is a stop token is the last one: "end" becomes its position, so later passes change nothing and
// the next text can go on from there.
// With PROMPT the tokens are all known: n = LANES and no token is written.
// Symbols: LANES (1 to 4), WIDTH, SLOTS (LANES + 1), FSTRIDE (32,768: bytes from a lane's final to the next's),
// PROMPT. One group of 64 threads. 16 + WIDTH / 64 VGPRs (at least 64), 32 SGPRs.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = best (8 B a lane), s5 = tokens, s6 = limit (8 B a lane), s7 = position (SLOTS - 1 words), s8 = reduce slots,
// s9 = final (FSTRIDE a lane), s10 = hook_final, s11 = end (last position a token may be written to) and
// after it two stop tokens, s12 = slot.
.ifndef SLOTS
  .set SLOTS, LANES + 1
.endif
.ifndef FSTRIDE
  .set FSTRIDE, 32768
.endif
  s_buffer_load_dword s14, s[0:3], s7      // p
  s_buffer_load_dwordx4 s[24:27], s[0:3], s11      // end, two stop tokens
  s_buffer_load_dword s18, s[0:3], s12     // slot
  s_waitcnt lgkmcnt(0)
  s_mov_b32 s15, s24                       // end
  s_lshl_b32 s16, s14, 2
  s_add_u32 s16, s16, s5                   // &tokens[p]
  .set k, 0
  .rept LANES
  buffer_load_dword v[2+k], off, s[0:3], s4 offset:k*8 glc       // pick of lane k
    .if k > 0
  buffer_load_dword v[6+k], off, s[0:3], s16 offset:k*4 glc      // its token, tokens[p + k]
    .endif
    .set k, k + 1
  .endr
  s_waitcnt vmcnt(0)
.ifdef PROMPT
  s_mov_b32 s17, LANES                     // n
.else
  s_mov_b32 s17, 1                         // n
  .set k, 1
  .rept LANES - 1
  v_readfirstlane_b32 s20, v[6+k]
  v_readfirstlane_b32 s21, v[1+k]
  s_cmp_eq_u32 s20, s21
  s_cbranch_scc0 counted
  s_add_u32 s17, s17, 1
    .set k, k + 1
  .endr
counted:
  .set k, LANES
  .rept LANES                              // the last lane first, so that the first stop token counts
    .set k, k - 1
  s_cmp_gt_u32 s17, k
  s_cselect_b32 s20, 1, 0                  // is lane k's pick right?
  v_readfirstlane_b32 s21, v[2+k]
  s_cmp_eq_u32 s21, s25
  s_cselect_b32 s22, s20, 0
  s_cmp_eq_u32 s21, s26
  s_cselect_b32 s22, s20, s22
  s_add_u32 s23, s14, k + 1                // where it goes
  s_min_u32 s23, s23, s15
  s_cmp_lg_u32 s22, 0
  s_cselect_b32 s15, s23, s15
  .endr
  s_sub_u32 s20, s15, s14
  s_min_u32 s17, s17, s20                  // n = min(n, end - p)
.endif
  s_add_u32 s22, s14, s17                  // the new position
  s_add_u32 s18, s18, s17                  // the new slot
  s_cmp_lt_u32 s18, SLOTS
  s_cbranch_scc1 slot_ok
  s_sub_u32 s18, s18, SLOTS
slot_ok:
  s_cmp_eq_u32 s17, 0
  s_cbranch_scc1 stored
.ifndef PROMPT
  v_readfirstlane_b32 s19, v2
  .set k, 1
  .rept LANES - 1
  v_readfirstlane_b32 s20, v[2+k]
  s_cmp_gt_u32 s17, k
  s_cselect_b32 s19, s20, s19              // pick of lane n - 1
    .set k, k + 1
  .endr
  v_mov_b32 v12, s19
  s_lshl_b32 s20, s22, 2
  s_add_u32 s20, s20, s5
  buffer_store_dword v12, off, s[0:3], s20
.endif
  s_sub_u32 s20, s17, 1
  s_mul_i32 s20, s20, FSTRIDE
  s_add_u32 s20, s20, s9                   // final of lane n - 1
  v_lshlrev_b32 v1, 4, v0
  .set i, 0
  .rept WIDTH / 256
  s_add_u32 s23, s20, i * 1024
  buffer_load_dwordx4 v[16+i*4:19+i*4], v1, s[0:3], s23 offen glc
    .set i, i + 1
  .endr
  s_waitcnt vmcnt(0)
  .set i, 0
  .rept WIDTH / 256
  s_add_u32 s23, s10, i * 1024
  buffer_store_dwordx4 v[16+i*4:19+i*4], v1, s[0:3], s23 offen
    .set i, i + 1
  .endr
stored:
  s_mov_b64 exec, 1
  v_mov_b32 v10, 0
  v_mov_b32 v11, 0
  v_mov_b32 v9, s18
  buffer_store_dword v9, off, s[0:3], s12
.ifndef PROMPT
  v_mov_b32 v8, s15
  buffer_store_dword v8, off, s[0:3], s11
.endif
  .set k, 0
  .rept SLOTS - 1                          // the positions of as many lanes as any pass has
  s_add_u32 s23, s22, k
  v_mov_b32 v[12+k], s23
  buffer_store_dword v[12+k], off, s[0:3], s7 offset:k*4
    .set k, k + 1
  .endr
  .set k, 0
  .rept LANES
  buffer_store_dwordx2 v[10:11], off, s[0:3], s4 offset:k*8
  buffer_store_dwordx2 v[10:11], off, s[0:3], s6 offset:k*8
    .set k, k + 1
  .endr
  .set i, 0
  .rept LANES * 2
  buffer_store_dword v10, off, s[0:3], s8 offset:128+i*256
    .set i, i + 1
  .endr
  s_endpgm
