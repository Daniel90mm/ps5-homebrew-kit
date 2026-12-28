// Bonsai's linear attention after attn_qkv, bonsai_mix.s with the same results but fewer waits: it adds
// sliced_group.s's 3 segments itself (hsum.s's order), asks for all 4 positions at once, and also keeps the keys by
// position for gla_replay.s. Scale the sums to floats, keep them in a ring by position, mix the last 4 positions'
// (ssm_conv1d), silu, and divide each query and key head (128 values) by its norm.
// The ring is [8 positions][8,192 floats]; it must be zero at the start of a text. Vectors of one pass read each
// other's inputs, not the ring, so they run at once, and a rejected token's slot is written again in time.
// Group x = 128 channels (64 of them), group y = vector k (position p + k). Thread t: channels t and t + 64.
// Out, 8,192 floats: q (16 heads), k (16 heads), v (32 heads).
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = attn_qkv's 3 parts of 8,192 rows (vector k at
// + k * YSTRIDE), s5 = ring, s6 = conv weights [8,192 channels][4], s7 = out (vector k at + k * 32,768), s8 = the
// word with p, s9 = max slots of attn_qkv's input (at + k * 512 + 128), s10 = gla_replay.s's updates: keys at
// + (position % 16) * 32,768. s11, s12 = group. Symbols: YSTRIDE, INV_TOP. 48 VGPRs, 32 SGPRs.
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mov_b32 m0, -1
  s_buffer_load_dword s13, s[0:3], s8     // p
  s_add_u32 s9, s9, 128
  s_lshl_b32 s14, s11, 9                  // 128 channels * 4 bytes
  s_add_u32 s4, s4, s14
  s_add_u32 s5, s5, s14
  s_lshl_b32 s15, s11, 11                 // 128 channels * 16 bytes
  s_add_u32 s6, s6, s15
  v_lshlrev_b32 v1, 2, v0                 // t * 4
  v_lshlrev_b32 v2, 4, v0                 // t * 16
  buffer_load_dwordx4 v[8:11], v2, s[0:3], s6 offen
  buffer_load_dwordx4 v[12:15], v2, s[0:3], s6 offen offset:1024
  s_waitcnt lgkmcnt(0)
  s_add_u32 s13, s13, s12                 // p + k
.macro ask i                              // position p + k - 3 + i: two channels to v[16+6i:17+6i]
  s_add_u32 s16, s12, \i
  s_cmp_ge_u32 s16, 3
  s_cbranch_scc0 past_\@
  s_sub_u32 s16, s16, 3                   // a vector of this pass: 3 segments, and its scale
  s_mul_i32 s17, s16, YSTRIDE
  s_add_u32 s17, s17, s4
  s_lshl_b32 s18, s16, 9
  s_add_u32 s18, s18, s9
  buffer_load_dword v[40+\i], off, s[0:3], s18 glc
    .set j, 0
    .rept 3
  buffer_load_dword v[16+6*\i+2*j], v1, s[0:3], s17 offen glc
  buffer_load_dword v[17+6*\i+2*j], v1, s[0:3], s17 offen offset:256 glc
  s_add_u32 s17, s17, 32768
    .set j, j + 1
    .endr
  s_branch asked_\@
past_\@:
  s_add_u32 s17, s13, \i + 5
  s_and_b32 s17, s17, 7
  s_lshl_b32 s17, s17, 15
  s_add_u32 s17, s17, s5
  buffer_load_dword v[16+6*\i], v1, s[0:3], s17 offen glc
  buffer_load_dword v[17+6*\i], v1, s[0:3], s17 offen offset:256 glc
asked_\@:
.endm
.macro use i
  s_add_u32 s16, s12, \i
  s_cmp_ge_u32 s16, 3
  s_cbranch_scc0 ready_\@
  v_mul_f32 v3, INV_TOP, v[40+\i]
    .set j, 0
    .rept 2
  v_add_f32 v[16+6*\i+j], v[16+6*\i+j], v[18+6*\i+j]
  v_add_f32 v[16+6*\i+j], v[16+6*\i+j], v[20+6*\i+j]
  v_mul_f32 v[16+6*\i+j], v[16+6*\i+j], v3
    .set j, j + 1
    .endr
ready_\@:
  v_mac_f32 v6, v[16+6*\i], v[8+\i]
  v_mac_f32 v7, v[17+6*\i], v[12+\i]
.endm
  .irp i, 0, 1, 2, 3
  ask \i
  .endr
  v_mov_b32 v6, 0                         // the two mixed values
  v_mov_b32 v7, 0
  s_waitcnt vmcnt(0)
  .irp i, 0, 1, 2, 3
  use \i
  .endr
  s_and_b32 s17, s13, 7                   // this vector's own, to the ring
  s_lshl_b32 s17, s17, 15
  s_add_u32 s17, s17, s5
  buffer_store_dword v34, v1, s[0:3], s17 offen
  buffer_store_dword v35, v1, s[0:3], s17 offen offset:256
  .irp a, 6, 7                            // silu: x / (1 + exp(-x))
  v_mul_f32 v3, 0xbfb8aa3b, v\a
  v_exp_f32 v3, v3
  v_add_f32 v3, 1.0, v3
  v_rcp_f32 v3, v3
  v_mul_f32 v\a, v\a, v3
  .endr
  s_cmp_ge_u32 s11, 32                    // values are not normalized
  s_cbranch_scc1 store
  v_mul_f32 v3, v6, v6
  v_mac_f32 v3, v7, v7
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v4, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v3, v3, v4
  .endr
  v_readlane_b32 s16, v3, 32
  v_readlane_b32 s17, v3, 0
  v_mov_b32 v3, s17
  v_add_f32 v3, s16, v3
  v_sqrt_f32 v3, v3
  v_max_f32 v3, 0x358637bd, v3
  v_rcp_f32 v3, v3
  v_mul_f32 v6, v6, v3
  v_mul_f32 v7, v7, v3
  s_cmp_ge_u32 s11, 16                    // keys: also to the updates of this position
  s_cbranch_scc0 store
  s_and_b32 s17, s13, 15
  s_lshl_b32 s17, s17, 15
  s_add_u32 s17, s17, s10
  s_lshl_b32 s16, s11, 9
  s_add_u32 s17, s17, s16
  s_sub_u32 s17, s17, 8192                // head 16 is the first key head
  buffer_store_dword v6, v1, s[0:3], s17 offen
  buffer_store_dword v7, v1, s[0:3], s17 offen offset:256
store:
  s_lshl_b32 s14, s12, 15
  s_add_u32 s7, s7, s14
  s_lshl_b32 s14, s11, 9
  s_add_u32 s7, s7, s14
  buffer_store_dword v6, v1, s[0:3], s7 offen
  buffer_store_dword v7, v1, s[0:3], s7 offen offset:256
  s_endpgm
