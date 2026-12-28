// A first small job, to see that the chip works: out[i] = 3 * i + 1. For gfx1013, 64 threads a group.
// User data: s[0:3] output buffer. s4 = group number, v0 = thread 0..63.
  s_lshl_b32 s4, s4, 6
  v_add_co_u32 v0, vcc, s4, v0
  v_lshlrev_b32 v1, 1, v0
  v_add_co_u32 v1, vcc, v1, v0
  v_add_co_u32 v1, vcc, 1, v1
  v_lshlrev_b32 v2, 2, v0
  buffer_store_dword v1, v2, s[0:3], 0 offen
  s_endpgm

  .rept 64            // the chip reads ahead of the end
  s_code_end
  .endr
