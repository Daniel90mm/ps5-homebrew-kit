// Bonsai's full attention between the matrices and attend256.s: a head's 256 sums to floats, and then
// QUERY: divided by their RMS, times attn_q_norm's weight, the first 64 turned by position (rotary, pairs i and
// i + 32), written as attend256.s's queries; and the head's gate, sigmoid of the next 256 sums, kept for later.
// KEYS: the same without a gate (attn_k_norm), as FP16 at position p + k of the key cache.
// VALUES: as they are, FP16 at position p + k of the value cache.
// Group x = head, group y = token k. Thread t: values t, t + 64, t + 128, t + 192. 4 query heads a key head.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = sums (token k at + k * IN_STRIDE; a query head is
// 512 floats: query, gate), s5 = out (queries: token k at + k * 32,768; caches: the layer's), s6 = 256 weights,
// s7 = turns [position][32 x (cos, sin)], s8 = positions of the tokens (word k = p + k), s9 = max slots of the
// sums' input (+ k * 512 + 128), s10 = gates (token k at + k * 16,384; head h at + h * 1,024).
// Layouts (attend256.s): queries, per key head 4,096 B: [k / 4][query slot][k % 4] floats; keys, per key head
// CONTEXT * 512 B: [p / 64][k / 4][p % 64][k % 4]; values: [p / 64][p % 64 / 4][k][p % 4].
// Symbols: QUERY | KEYS | VALUES, CONTEXT, IN_STRIDE, INV_TOP. 32 VGPRs, 32 SGPRs.
.ifndef IN_STRIDE
  .set IN_STRIDE, 65536
.endif
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mul_i32 s13, s12, IN_STRIDE
  s_add_u32 s4, s4, s13
  s_lshl_b32 s13, s12, 9
  s_add_u32 s9, s9, s13
  s_add_u32 s9, s9, 128
  s_buffer_load_dword s14, s[0:3], s9     // largest |input|
  s_lshl_b32 s13, s12, 2
  s_add_u32 s8, s8, s13
  s_buffer_load_dword s15, s[0:3], s8     // position
.ifdef QUERY
  s_lshl_b32 s13, s11, 11                 // a head in: 512 floats
.else
  s_lshl_b32 s13, s11, 10
.endif
  s_add_u32 s4, s4, s13
  v_lshlrev_b32 v1, 2, v0
  .set j, 0
  .rept 4
  buffer_load_dword v[4+j], v1, s[0:3], s4 offen offset:j*256 glc
  .set j, j + 1
  .endr
.ifndef VALUES
  v_xor_b32 v2, 32, v0
  v_lshlrev_b32 v2, 2, v2
  buffer_load_dword v8, v2, s[0:3], s4 offen glc        // the turn's other value
  .set j, 0
  .rept 4
  buffer_load_dword v[12+j], v1, s[0:3], s6 offen offset:j*256
  .set j, j + 1
  .endr
  v_xor_b32 v2, 32, v0
  v_and_b32 v2, 63, v2
  v_lshlrev_b32 v2, 2, v2
  buffer_load_dword v9, v2, s[0:3], s6 offen            // its weight
.endif
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_mov_b32 v3, s14
  v_mul_f32 v3, INV_TOP, v3
  .irp r, 4, 5, 6, 7
  v_mul_f32 v\r, v\r, v3
  .endr
.ifndef VALUES
  v_mul_f32 v8, v8, v3
  v_mul_f32 v10, v4, v4
  .irp r, 5, 6, 7
  v_mac_f32 v10, v\r, v\r
  .endr
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v11, v10 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v10, v10, v11
  .endr
  v_readlane_b32 s16, v10, 32
  v_readlane_b32 s17, v10, 0
  v_mov_b32 v10, s17
  v_add_f32 v10, s16, v10
  v_mul_f32 v10, 0x3b800000, v10          // / 256
  v_add_f32 v10, 0x358637bd, v10
  v_rsq_f32 v10, v10
  .set j, 0
  .rept 4
  v_mul_f32 v[4+j], v[4+j], v10
  v_mul_f32 v[4+j], v[4+j], v[12+j]
  .set j, j + 1
  .endr
  v_mul_f32 v8, v8, v10
  v_mul_f32 v8, v8, v9
  // turn: own * cos + other * (-sin for the first 32, sin for the next)
  s_lshl_b32 s16, s15, 8                  // 256 bytes a position
  s_add_u32 s7, s7, s16
  v_and_b32 v2, 31, v0
  v_lshlrev_b32 v2, 3, v2
  buffer_load_dwordx2 v[20:21], v2, s[0:3], s7 offen
  s_waitcnt vmcnt(0)
  v_mul_f32 v22, -1.0, v21
  v_cmp_gt_u32 vcc, 32, v0
  v_cndmask_b32 v22, v21, v22, vcc
  v_mul_f32 v4, v4, v20
  v_mac_f32 v4, v8, v22
.endif
  v_lshrrev_b32 v2, 2, v0                 // t / 4
  v_and_b32 v11, 3, v0                    // t % 4
.ifdef QUERY
  s_and_b32 s16, s11, 3                   // query slot
  s_lshr_b32 s17, s11, 2                  // key head
  s_mul_i32 s18, s12, 32768
  s_add_u32 s5, s5, s18
  s_lshl_b32 s17, s17, 12
  s_add_u32 s5, s5, s17
  s_lshl_b32 s16, s16, 4
  s_add_u32 s5, s5, s16
  v_lshlrev_b32 v2, 6, v2
  v_lshlrev_b32 v11, 2, v11
  v_add_i32 v2, vcc, v2, v11              // (k / 4) * 64 + (k % 4) * 4, k < 64
  .set j, 0
  .rept 4
  buffer_store_dword v[4+j], v2, s[0:3], s5 offen offset:j*1024
  .set j, j + 1
  .endr
  // the gate
  buffer_load_dword v[24], v1, s[0:3], s4 offen offset:1024 glc
  buffer_load_dword v[25], v1, s[0:3], s4 offen offset:1280 glc
  buffer_load_dword v[26], v1, s[0:3], s4 offen offset:1536 glc
  buffer_load_dword v[27], v1, s[0:3], s4 offen offset:1792 glc
  s_mul_i32 s18, s12, 16384
  s_add_u32 s10, s10, s18
  s_lshl_b32 s18, s11, 10
  s_add_u32 s10, s10, s18
  s_waitcnt vmcnt(0)
  .set j, 0
  .rept 4
  v_mul_f32 v[24+j], v[24+j], v3
  v_mul_f32 v[24+j], 0xbfb8aa3b, v[24+j]
  v_exp_f32 v[24+j], v[24+j]
  v_add_f32 v[24+j], 1.0, v[24+j]
  v_rcp_f32 v[24+j], v[24+j]
  buffer_store_dword v[24+j], v1, s[0:3], s10 offen offset:j*256
  .set j, j + 1
  .endr
.else
  s_mul_i32 s16, s11, CONTEXT*512
  s_add_u32 s5, s5, s16
  s_lshr_b32 s16, s15, 6
  s_lshl_b32 s16, s16, 15
  s_add_u32 s5, s5, s16
.endif
.ifdef KEYS
  s_and_b32 s16, s15, 63
  s_lshl_b32 s16, s16, 3
  s_add_u32 s5, s5, s16
  v_lshlrev_b32 v2, 9, v2
  v_lshlrev_b32 v11, 1, v11
  v_add_i32 v2, vcc, v2, v11              // (k / 4) * 512 + (k % 4) * 2, k < 64
  .set j, 0
  .rept 4
  tbuffer_store_format_x v[4+j], v2, s[0:3], dfmt:2, nfmt:7, s5 offen
  s_add_u32 s5, s5, 8192                  // 64 values of k: 16 * 512 bytes
  .set j, j + 1
  .endr
.endif
.ifdef VALUES
  s_and_b32 s16, s15, 60
  s_lshl_b32 s16, s16, 9
  s_add_u32 s5, s5, s16
  s_and_b32 s16, s15, 3
  s_lshl_b32 s16, s16, 1
  s_add_u32 s5, s5, s16
  v_lshlrev_b32 v2, 3, v0                 // k * 8
  .set j, 0
  .rept 4
  tbuffer_store_format_x v[4+j], v2, s[0:3], dfmt:2, nfmt:7, s5 offen offset:j*512
  .set j, j + 1
  .endr
.endif
  s_endpgm
