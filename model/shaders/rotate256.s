// Whole-number sums to floats, turned by their position (rotary), for HEAD_DIM = 256.
// One group per 128 values (2 groups per 256-dim head). Clears the sums for the next use.
// The unturned row (cos 1, sin 0 at turns + CONTEXT * 1024) makes it a plain conversion.
// Symbols: QUERY | KEYS | VALUES, GQA (3 for 10B, 2 for 1B), CONTEXT (for KEYS/VALUES).
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = sums, s5 = output, s6 = factor, s7 = weight scale (float), s8 = rows of 128 (cos, sin) pairs,
// s9 = where the position is, s10 = bytes a position moves the row (1024 or 0).
// s11 = group_x (head * 2 + half), v0 = thread 0..63.
// Layouts matching attend256.s (value k of head h at position p):
//   QUERY:  fp32, per kv_head (4,096 B): [k / 4][q_slot][k % 4] (4 padded slots per kv_head)
//   KEYS:   fp16, per kv_head: [p / 64][k / 4][p % 64][k % 4] (32,768 B per 64 pos)
//   VALUES: fp16, per kv_head: [p / 64][p % 64 / 4][k][p % 4] (32,768 B per 64 pos)
  s_buffer_load_dword s15, s[0:3], s6
  s_buffer_load_dword s13, s[0:3], s9
  s_lshr_b32 s12, s11, 1           // head
  s_and_b32 s17, s11, 1            // half (0 -> k 0..63 & 128..191, 1 -> k 64..127 & 192..255)
  s_lshl_b32 s18, s17, 6           // half * 64
  v_add_i32 v13, vcc, s18, v0      // k_first (0..127)
  s_waitcnt lgkmcnt(0)
  s_mul_i32 s14, s13, s10
  s_add_u32 s8, s8, s14
  v_lshlrev_b32 v2, 3, v13         // k_first * 8
  buffer_load_dwordx2 v[6:7], v2, s[0:3], s8 offen
  s_lshl_b32 s14, s12, 10          // head * 1024 bytes (256 int32)
  v_lshlrev_b32 v1, 2, v13
  v_add_i32 v1, vcc, s14, v1
  buffer_load_dword v4, v1, s[0:3], s4 offen glc
  buffer_load_dword v5, v1, s[0:3], s4 offen offset:512 glc
.ifdef QUERY
  v_lshrrev_b32 v11, 2, v13        // k_first / 4
  v_and_b32 v12, 3, v13            // k_first % 4
  .if GQA == 2
  s_lshr_b32 s14, s12, 1
  s_and_b32 s16, s12, 1
  .else
  s_mov_b32 s14, 0
  s_mov_b32 s16, s12
gqa_div:
  s_cmp_lt_u32 s16, GQA
  s_cbranch_scc1 gqa_done
  s_sub_u32 s16, s16, GQA
  s_add_u32 s14, s14, 1
  s_branch gqa_div
gqa_done:
  .endif
  s_lshl_b32 s14, s14, 12          // kv_head * 4096
  s_add_u32 s5, s5, s14
  s_lshl_b32 s16, s16, 4           // q_slot * 16
  s_add_u32 s5, s5, s16
  s_add_u32 s16, s5, 2048          // for k + 128 (+32 * 64 B)
  v_lshlrev_b32 v11, 6, v11
  v_lshlrev_b32 v12, 2, v12
  v_add_i32 v11, vcc, v11, v12
.else
  s_mul_i32 s14, s12, CONTEXT*512
  s_add_u32 s5, s5, s14
  s_lshr_b32 s14, s13, 6
  s_lshl_b32 s14, s14, 15          // 32,768 B per 64 pos
  s_add_u32 s5, s5, s14
.endif
.ifdef KEYS
  v_lshrrev_b32 v11, 2, v13        // k_first / 4
  v_and_b32 v12, 3, v13            // k_first % 4
  s_and_b32 s14, s13, 63
  s_lshl_b32 s14, s14, 3
  s_add_u32 s5, s5, s14
  s_add_u32 s16, s5, 16384         // for k + 128 (+32 * 512 B)
  v_lshlrev_b32 v11, 9, v11
  v_lshlrev_b32 v12, 1, v12
  v_add_i32 v11, vcc, v11, v12
.endif
.ifdef VALUES
  s_and_b32 s14, s13, 60
  s_lshl_b32 s14, s14, 9           // (p % 64 / 4) * 2048
  s_add_u32 s5, s5, s14
  s_and_b32 s14, s13, 3
  s_lshl_b32 s14, s14, 1           // (p % 4) * 2
  s_add_u32 s5, s5, s14
  s_add_u32 s16, s5, 1024          // for k + 128 (+128 * 8 B)
  v_lshlrev_b32 v11, 3, v13        // k_first * 8
.endif
  v_mov_b32 v10, 0
  s_waitcnt vmcnt(0)
  buffer_store_dword v10, v1, s[0:3], s4 offen
  buffer_store_dword v10, v1, s[0:3], s4 offen offset:512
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
