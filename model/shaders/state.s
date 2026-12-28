// Stand-in for a recurrent layer, to test the slot selection of speculative passes on the GPU.
// A layer with a state S has LANES + 1 slots of it. "slot" (in GPU memory) names the one with the state after
// position p - 1. Lane k reads slot (slot + k) mod (LANES + 1) and writes the next one, so no lane ever writes
// over the committed slot; accept.s moves "slot" by the number of right tokens. Nothing is copied and the
// command list is the same every pass. Lanes run one after the other (each needs the one before).
// Here: new[i] = old[i] * 3 + tokens[p + k] + i, 64 words. A convolution's last inputs need no slots:
// keep them at position % 8, as keys and values are kept by position.
// Symbols: LANES, LANE. One group of 64 threads. 8 VGPRs, 16 SGPRs.
// User data: s[0:3] = all GPU memory; s4 = slots (256 B each), s5 = tokens, s6 = position, s7 = slot.
  s_buffer_load_dword s10, s[0:3], s6      // p
  s_buffer_load_dword s11, s[0:3], s7      // slot
  s_waitcnt lgkmcnt(0)
  s_add_u32 s10, s10, LANE
  s_lshl_b32 s10, s10, 2
  s_add_u32 s10, s10, s5
  s_buffer_load_dword s12, s[0:3], s10     // tokens[p + LANE]
  s_add_u32 s11, s11, LANE
  s_cmp_lt_u32 s11, LANES + 1
  s_cbranch_scc1 in_ok
  s_sub_u32 s11, s11, LANES + 1
in_ok:
  s_add_u32 s13, s11, 1
  s_cmp_lt_u32 s13, LANES + 1
  s_cbranch_scc1 out_ok
  s_sub_u32 s13, s13, LANES + 1
out_ok:
  s_lshl_b32 s11, s11, 8
  s_add_u32 s11, s11, s4
  s_lshl_b32 s13, s13, 8
  s_add_u32 s13, s13, s4
  v_lshlrev_b32 v1, 2, v0
  buffer_load_dword v2, v1, s[0:3], s11 offen glc
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_mul_lo_u32 v2, v2, 3
  v_add_i32 v2, vcc, v2, v0
  v_add_i32 v2, vcc, s12, v2
  buffer_store_dword v2, v1, s[0:3], s13 offen
  s_endpgm
