// The segments' parts of sliced_group.s added up, in order, to one float a row.
// User data: s[0:3] = all GPU memory; s4 = parts (segment s at parts + s * rows * 4), s5 = output (may be parts),
// s6 = rows / 64. s7 = which 64 rows (group x), v0 = thread. Symbol SEG: segments.
  s_lshl_b32 s8, s7, 8
  v_lshlrev_b32 v1, 2, v0
  v_add_i32 v1, vcc, s8, v1
  buffer_load_dword v2, v1, s[0:3], s4 offen glc
  s_lshl_b32 s9, s6, 8
  s_mov_b32 s10, s4
  .rept SEG - 1
  s_add_u32 s10, s10, s9
  buffer_load_dword v3, v1, s[0:3], s10 offen glc
  s_waitcnt vmcnt(0)
  v_add_f32 v2, v2, v3
  .endr
  s_waitcnt vmcnt(0)
  buffer_store_dword v2, v1, s[0:3], s5 offen
  s_endpgm
