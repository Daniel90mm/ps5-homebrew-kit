// Whole-number sums to floats, turned by their position (rotary). One group per 128 values.
// Clears the sums for the next use. The unturned row (cos 1, sin 0) makes it a plain conversion.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = sums, s5 = output, s6 = factor, s7 = weight scale (float), s8 = rows of (cos, sin) pairs,
// s9 = where the position is, s10 = bytes a position moves the row. s11 = head, v0 = thread 0..63.
// The output has the order in which attend.s reads it. Value k of head h at position p:
//   QUERY: 32-bit floats, for each 4 key heads: [k / 4][h % 4][k % 4]
//   KEYS: 16-bit floats, a head: [p / 64][k / 4][p % 64][k % 4]
//   VALUES: 16-bit floats, a head: [p / 64][p % 64 / 4][k][p % 4]
  s_buffer_load_dword s15, s[0:3], s6
  s_buffer_load_dword s13, s[0:3], s9
  s_waitcnt lgkmcnt(0)
  s_mul_i32 s14, s13, s10
  s_add_u32 s8, s8, s14
  v_lshlrev_b32 v2, 3, v0
  buffer_load_dwordx2 v[6:7], v2, s[0:3], s8 offen
  s_lshl_b32 s12, s11, 9
  v_lshlrev_b32 v1, 2, v0
  v_add_i32 v1, vcc, s12, v1
  buffer_load_dword v4, v1, s[0:3], s4 offen glc
  buffer_load_dword v5, v1, s[0:3], s4 offen offset:256 glc
  v_lshrrev_b32 v11, 2, v0         // k / 4
  v_and_b32 v12, 3, v0             // k % 4
.ifdef QUERY
  s_lshr_b32 s14, s11, 2
  s_lshl_b32 s14, s14, 11
  s_add_u32 s5, s5, s14
  s_and_b32 s14, s11, 3
  s_lshl_b32 s14, s14, 4
  s_add_u32 s5, s5, s14
  s_add_u32 s16, s5, 1024          // for k + 64
  v_lshlrev_b32 v11, 6, v11
  v_lshlrev_b32 v12, 2, v12
.else
  s_mul_i32 s14, s11, CONTEXT*256
  s_add_u32 s5, s5, s14
  s_lshr_b32 s14, s13, 6
  s_lshl_b32 s14, s14, 14
  s_add_u32 s5, s5, s14
.endif
.ifdef KEYS
  s_and_b32 s14, s13, 63
  s_lshl_b32 s14, s14, 3
  s_add_u32 s5, s5, s14
  s_add_u32 s16, s5, 8192
  v_lshlrev_b32 v11, 9, v11
  v_lshlrev_b32 v12, 1, v12
.endif
.ifdef VALUES
  s_and_b32 s14, s13, 60
  s_lshl_b32 s14, s14, 8
  s_add_u32 s5, s5, s14
  s_and_b32 s14, s13, 3
  s_lshl_b32 s14, s14, 1
  s_add_u32 s5, s5, s14
  s_add_u32 s16, s5, 512
  v_lshlrev_b32 v11, 5, v11
  v_lshlrev_b32 v12, 3, v12
.endif
  v_add_i32 v11, vcc, v11, v12
  v_mov_b32 v10, 0
  s_waitcnt vmcnt(0)
  buffer_store_dword v10, v1, s[0:3], s4 offen
  buffer_store_dword v10, v1, s[0:3], s4 offen offset:256
  v_mov_b32 v3, s15
  v_mul_f32 v3, s7, v3
  v_cvt_f32_i32 v4, v4
  v_cvt_f32_i32 v5, v5
  v_mul_f32 v4, v4, v3
  v_mul_f32 v5, v5, v3
  v_mul_f32 v8, v4, v6
  v_mad_f32 v8, -v5, v7, v8
  v_mul_f32 v9, v5, v6
  v_mac_f32 v9, v4, v7
.ifdef QUERY
  buffer_store_dword v8, v11, s[0:3], s5 offen
  buffer_store_dword v9, v11, s[0:3], s16 offen
.else
  tbuffer_store_format_x v8, v11, s[0:3], dfmt:2, nfmt:7, s5 offen
  tbuffer_store_format_x v9, v11, s[0:3], dfmt:2, nfmt:7, s16 offen
.endif
  s_endpgm
