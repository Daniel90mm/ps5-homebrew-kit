// Bonsai's linear attention after attn_qkv: scale the 8,192 sums to floats, keep them in a ring by position, mix
// the last 4 positions' (ssm_conv1d), silu, and divide each query and key head (128 values) by its norm.
// The ring is [8 positions][8,192 floats]; it must be zero at the start of a text. Vectors of one pass read each
// other's inputs, not the ring, so they run at once, and a rejected token's slot is written again in time.
// Group x = 128 channels (64 of them), group y = vector k (position p + k). Thread t: channels t and t + 64.
// Out, 8,192 floats: q (16 heads), k (16 heads), v (32 heads).
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = attn_qkv's sums (vector k at + k * IN_STRIDE),
// s5 = ring, s6 = conv weights [8,192 channels][4], s7 = out (vector k at + k * 32,768), s8 = the word with p,
// s9 = max slots of attn_qkv's input (at + k * 512 + 128). Symbols: IN_STRIDE, INV_TOP. 24 VGPRs, 32 SGPRs.
.ifndef IN_STRIDE
  .set IN_STRIDE, 65536
.endif
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mov_b32 m0, -1
  s_buffer_load_dword s12, s[0:3], s8     // p
  s_add_u32 s9, s9, 128
  s_lshl_b32 s14, s10, 9                  // 128 channels * 4 bytes
  s_add_u32 s4, s4, s14
  s_lshl_b32 s14, s10, 11                 // 128 channels * 16 bytes
  s_add_u32 s6, s6, s14
  s_waitcnt lgkmcnt(0)
  s_add_u32 s12, s12, s11                 // p + k
  v_lshlrev_b32 v1, 2, v0                 // t * 4
  v_lshlrev_b32 v2, 4, v0                 // t * 16
  buffer_load_dwordx4 v[8:11], v2, s[0:3], s6 offen
  buffer_load_dwordx4 v[12:15], v2, s[0:3], s6 offen offset:1024
  v_mov_b32 v6, 0                         // the two mixed values
  v_mov_b32 v7, 0
.macro term i
  s_add_u32 s13, s11, \i                  // m = k - 3 + i, as k + i >= 3
  s_cmp_ge_u32 s13, 3
  s_cbranch_scc0 past_\@
  s_sub_u32 s13, s13, 3                   // a vector of this pass
  s_mul_i32 s14, s13, IN_STRIDE
  s_add_u32 s14, s14, s4
  s_lshl_b32 s15, s13, 9
  s_add_u32 s15, s15, s9
  s_buffer_load_dword s16, s[0:3], s15
  buffer_load_dword v4, v1, s[0:3], s14 offen glc
  buffer_load_dword v5, v1, s[0:3], s14 offen offset:256 glc
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_mov_b32 v3, s16
  v_mul_f32 v3, INV_TOP, v3
  v_mul_f32 v4, v4, v3
  v_mul_f32 v5, v5, v3
  s_branch have_\@
past_\@:
  s_add_u32 s13, s12, \i                  // position p + k - 3 + i, kept at position % 8
  s_add_u32 s13, s13, 5
  s_and_b32 s13, s13, 7
  s_lshl_b32 s13, s13, 15
  s_add_u32 s13, s13, s5
  s_lshl_b32 s14, s10, 9
  s_add_u32 s13, s13, s14
  buffer_load_dword v4, v1, s[0:3], s13 offen glc
  buffer_load_dword v5, v1, s[0:3], s13 offen offset:256 glc
  s_waitcnt vmcnt(0)
have_\@:
    .if \i == 3
  s_and_b32 s13, s12, 7
  s_lshl_b32 s13, s13, 15
  s_add_u32 s13, s13, s5
  s_lshl_b32 s14, s10, 9
  s_add_u32 s13, s13, s14
  buffer_store_dword v4, v1, s[0:3], s13 offen
  buffer_store_dword v5, v1, s[0:3], s13 offen offset:256
    .endif
  v_mac_f32 v6, v4, v[8+\i]
  v_mac_f32 v7, v5, v[12+\i]
.endm
  term 0
  term 1
  term 2
  term 3
  s_waitcnt expcnt(0)                     // the ring's store has read its values
  .irp a, 6, 7                            // silu: x / (1 + exp(-x))
  v_mul_f32 v3, 0xbfb8aa3b, v\a
  v_exp_f32 v3, v3
  v_add_f32 v3, 1.0, v3
  v_rcp_f32 v3, v3
  v_mul_f32 v\a, v\a, v3
  .endr
  s_cmp_ge_u32 s10, 32                    // values are not normalized
  s_cbranch_scc1 store
  v_mul_f32 v3, v6, v6
  v_mac_f32 v3, v7, v7
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v4, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v3, v3, v4
  .endr
  v_readlane_b32 s13, v3, 32
  v_readlane_b32 s14, v3, 0
  v_mov_b32 v3, s14
  v_add_f32 v3, s13, v3
  v_sqrt_f32 v3, v3
  v_max_f32 v3, 0x358637bd, v3
  v_rcp_f32 v3, v3
  v_mul_f32 v6, v6, v3
  v_mul_f32 v7, v7, v3
store:
  s_lshl_b32 s14, s11, 15
  s_add_u32 s7, s7, s14
  s_lshl_b32 s14, s10, 9
  s_add_u32 s7, s7, s14
  buffer_store_dword v6, v1, s[0:3], s7 offen
  buffer_store_dword v7, v1, s[0:3], s7 offen offset:256
  s_endpgm
