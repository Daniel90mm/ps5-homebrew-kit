// After mix_parts.s without its own stores: the scaled sums of a pass's last 3 tokens that count, to their slots of the
// convolution's ring, place % 8, as mix_parts.s writes them. Group x = 128 channels, group y: token n - 1 - y.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = attn_qkv's 3 parts of 8,192 rows (token k at + k * YSTRIDE),
// s5 = ring, s6 = max slots of attn_qkv's input (+ k * 512 + 128), s7 = begin.s's places. s8, s9 = group.
// Symbols: YSTRIDE, INV_TOP. 12 VGPRs, 16 SGPRs.
  s_buffer_load_dword s10, s[0:3], s7     // p
  s_add_u32 s7, s7, 132
  s_buffer_load_dword s11, s[0:3], s7     // n
  v_lshlrev_b32 v1, 2, v0
  s_waitcnt lgkmcnt(0)
  s_cmp_gt_u32 s11, s9
  s_cbranch_scc0 done
  s_sub_u32 s11, s11, 1
  s_sub_u32 s11, s11, s9                  // the token
  s_add_u32 s10, s10, s11
  s_and_b32 s10, s10, 7
  s_lshl_b32 s10, s10, 15
  s_add_u32 s5, s5, s10
  s_lshl_b32 s10, s8, 9
  s_add_u32 s5, s5, s10
  s_add_u32 s4, s4, s10
  s_mul_i32 s10, s11, YSTRIDE
  s_add_u32 s4, s4, s10
  s_lshl_b32 s10, s11, 9
  s_add_u32 s6, s6, s10
  buffer_load_dword v3, off, s[0:3], s6 offset:128 glc
  .set j, 0
  .rept 3
  buffer_load_dword v[4+2*j], v1, s[0:3], s4 offen glc
  buffer_load_dword v[5+2*j], v1, s[0:3], s4 offen offset:256 glc
  s_add_u32 s4, s4, 32768
  .set j, j + 1
  .endr
  s_waitcnt vmcnt(0)
  v_mul_f32 v3, INV_TOP, v3
  .set j, 0
  .rept 2
  v_add_f32 v[4+j], v[4+j], v[6+j]
  v_add_f32 v[4+j], v[4+j], v[8+j]
  v_mul_f32 v[4+j], v[4+j], v3
  .set j, j + 1
  .endr
  buffer_store_dword v4, v1, s[0:3], s5 offen
  buffer_store_dword v5, v1, s[0:3], s5 offen offset:256
done:
  s_endpgm
