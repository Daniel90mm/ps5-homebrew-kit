// The final vectors of the last places, for the guesses of Bonsai's MTP head. The row of the head for place q needs
// the final vector of place q - 1; it is kept in slot q % 8 of a ring. 4,096 floats a vector: 16 groups of 64 threads.
// KEEP: a pass over the places p, p + 1, .. has made its final vectors: lane k goes to slot (p + 1 + k) % 8. Lanes
//       that turn out to be wrong guesses are written over by the next pass.
// Else: b = max(p - 2, 0) is written to "back" as the words b, b + 1, b + 2, and the vectors of the rows b + k are
//       taken out of the ring, lane k at out + k * 32,768.
// Group x = which 256 floats, group y = lane k. 8 VGPRs, 24 SGPRs. Symbol: KEEP.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = the pass's final vectors (lane k at + k * 32,768) or
// out, s5 = ring (slots of 16,384 bytes), s6 = the word with p, s7 = back.
  s_buffer_load_dword s10, s[0:3], s6      // p
  s_lshl_b32 s11, s9, 15
  s_add_u32 s4, s4, s11
  v_lshlrev_b32 v1, 4, v0
  s_waitcnt lgkmcnt(0)
.ifdef KEEP
  s_add_u32 s10, s10, 1
.else
  s_max_u32 s10, s10, 2
  s_sub_u32 s10, s10, 2                    // b
.endif
  s_add_u32 s10, s10, s9                   // the row's place
  s_and_b32 s12, s10, 7
  s_lshl_b32 s12, s12, 14
  s_add_u32 s5, s5, s12
  s_lshl_b32 s13, s8, 10
  s_add_u32 s4, s4, s13
  s_add_u32 s5, s5, s13
.ifdef KEEP
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
  s_waitcnt vmcnt(0)
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s5 offen
.else
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s5 offen glc
  s_waitcnt vmcnt(0)
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s4 offen
  s_cmp_eq_u32 s8, 0
  s_cbranch_scc0 done
  s_mov_b64 exec, 1
  s_lshl_b32 s13, s9, 2
  s_add_u32 s7, s7, s13
  v_mov_b32 v2, s10
  buffer_store_dword v2, off, s[0:3], s7
done:
.endif
  s_endpgm
