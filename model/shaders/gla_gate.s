// Bonsai's linear attention after the state step: each value head's 128 numbers divided by their RMS, times
// ssm_norm's weight, times silu(attn_gate). The heads go in as [repeat][key head] and come out as
// [key head][repeat], the order ssm_out's stored matrix takes. Group x = head in (32), group y = token k.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = gla.s's out, s5 = attn_gate's sums (token k at
// + k * GATE_STRIDE), s6 = 128 weights, s7 = out, s8 = max slots of attn_gate's input (+ k * 512 + 128).
// Symbols: GATE_STRIDE, INV_TOP. 16 VGPRs, 24 SGPRs.
.ifndef GATE_STRIDE
  .set GATE_STRIDE, 65536
.endif
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mul_i32 s11, s10, 32768
  s_add_u32 s4, s4, s11
  s_add_u32 s7, s7, s11
  s_mul_i32 s11, s10, GATE_STRIDE
  s_add_u32 s5, s5, s11
  s_lshl_b32 s11, s10, 9
  s_add_u32 s8, s8, s11
  s_add_u32 s8, s8, 128
  s_buffer_load_dword s12, s[0:3], s8
  s_lshl_b32 s11, s9, 9                   // head in
  s_add_u32 s4, s4, s11
  s_add_u32 s5, s5, s11
  s_and_b32 s13, s9, 15                   // key head
  s_lshr_b32 s14, s9, 4                   // repeat
  s_lshl_b32 s13, s13, 1
  s_add_u32 s13, s13, s14
  s_lshl_b32 s13, s13, 9
  s_add_u32 s7, s7, s13
  v_lshlrev_b32 v1, 2, v0
  buffer_load_dword v2, v1, s[0:3], s4 offen glc
  buffer_load_dword v3, v1, s[0:3], s4 offen offset:256 glc
  buffer_load_dword v4, v1, s[0:3], s5 offen glc
  buffer_load_dword v5, v1, s[0:3], s5 offen offset:256 glc
  buffer_load_dword v6, v1, s[0:3], s6 offen
  buffer_load_dword v7, v1, s[0:3], s6 offen offset:256
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  v_mul_f32 v8, v2, v2
  v_mac_f32 v8, v3, v3
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v9, v8 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v8, v8, v9
  .endr
  v_readlane_b32 s15, v8, 32
  v_readlane_b32 s16, v8, 0
  v_mov_b32 v8, s16
  v_add_f32 v8, s15, v8
  v_mul_f32 v8, 0x3c000000, v8            // / 128
  v_add_f32 v8, 0x358637bd, v8
  v_rsq_f32 v8, v8
  v_mov_b32 v9, s12
  v_mul_f32 v9, INV_TOP, v9
  .irp a, 4, 5
  v_mul_f32 v\a, v\a, v9
  v_mul_f32 v10, 0xbfb8aa3b, v\a
  v_exp_f32 v10, v10
  v_add_f32 v10, 1.0, v10
  v_rcp_f32 v10, v10
  v_mul_f32 v\a, v\a, v10                 // silu
  .endr
  v_mul_f32 v2, v2, v8
  v_mul_f32 v3, v3, v8
  v_mul_f32 v2, v2, v6
  v_mul_f32 v3, v3, v7
  v_mul_f32 v2, v2, v4
  v_mul_f32 v3, v3, v5
  buffer_store_dword v2, v1, s[0:3], s7 offen
  buffer_store_dword v3, v1, s[0:3], s7 offen offset:256
  s_endpgm
