// Bonsai's gated linear attention: the state step of one head for LANES tokens, one after the other.
// A head's state S is [128 keys][128 values]. For each token: S *= decay; S += key (value - key S) beta;
// out = query S / sqrt(128). decay = exp(a softplus(alpha + bias)), beta = sigmoid(beta).
// Thread = one value column: it keeps its 128 numbers in registers over all tokens, so S is read once.
// SLOTS copies of the states (SLOT_BYTES apart); the word at s8 names the one with the state after position
// p - 1. It is read, token k writes slot + k + 1 (mod SLOTS): the committed state is never written.
// A head's state is kept as [key / 4][128 values][4 keys], 64 KB; head h at + h * 65,536.
// Group x = head * 2 + half of the values (64 groups). Value head h reads key head h % 16.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = bonsai_mix.s's out (token k at + k * 32,768),
// s5 = alpha and beta of token k at + k * DSTRIDE (32 floats each), s6 = 32 floats a, then 32 floats bias,
// s7 = states, s8 = slot word, s9 = out, 32 heads x 128 floats (token k at + k * 32,768).
// Symbols: LANES 1..3, SLOTS, SLOT_BYTES, DSTRIDE. 148 VGPRs, 100 SGPRs.
.ifndef LANES
  .set LANES, 1
.endif
.ifndef SLOTS
  .set SLOTS, 4
.endif
.ifndef SLOT_BYTES
  .set SLOT_BYTES, 32 * 65536
.endif
.ifndef DSTRIDE
  .set DSTRIDE, 256
.endif
  s_lshr_b32 s11, s10, 1                  // value head h
  s_and_b32 s12, s10, 1
  s_lshl_b32 s12, s12, 6
  v_add_i32 v1, vcc, s12, v0              // value column
  v_lshlrev_b32 v2, 4, v1                 // * 16: its place in a chunk of the state
  v_lshlrev_b32 v3, 2, v1                 // * 4
  s_and_b32 s13, s11, 15
  s_lshl_b32 s13, s13, 9                  // key head h % 16: 512 bytes of q and of k
  s_lshl_b32 s14, s11, 9                  // value head h: 512 bytes of v
  s_add_u32 s15, s4, s13                  // q
  s_add_u32 s16, s15, 8192                // k
  s_add_u32 s17, s4, s14
  s_add_u32 s17, s17, 16384               // v
  s_lshl_b32 s18, s11, 2
  s_add_u32 s19, s5, s18                  // alpha; beta is 128 bytes on
  s_add_u32 s20, s6, s18                  // a; bias is 128 bytes on
  s_lshl_b32 s21, s11, 16
  s_add_u32 s7, s7, s21                   // this head's state in slot 0
  s_lshl_b32 s21, s11, 9
  s_add_u32 s9, s9, s21
  s_buffer_load_dword s22, s[0:3], s8     // slot
  s_buffer_load_dword s23, s[0:3], s20
  s_add_u32 s20, s20, 128
  s_buffer_load_dword s24, s[0:3], s20
  s_waitcnt lgkmcnt(0)
  s_mul_i32 s25, s22, SLOT_BYTES
  s_add_u32 s25, s25, s7
  .set c, 0
  .rept 32
  buffer_load_dwordx4 v[16+c*4:19+c*4], v2, s[0:3], s25 offen offset:(c%2)*2048 glc
    .if c % 2 == 1
  s_add_u32 s25, s25, 4096
    .endif
  .set c, c + 1
  .endr
  .set lane, 0
  .rept LANES
  // this token's numbers
  s_add_u32 s26, s17, lane*32768
  buffer_load_dword v4, v3, s[0:3], s26 offen glc      // value
  s_add_u32 s26, s19, lane*DSTRIDE
  s_buffer_load_dword s27, s[0:3], s26    // alpha
  s_add_u32 s26, s26, 128
  s_buffer_load_dword s28, s[0:3], s26    // beta
  s_add_u32 s29, s16, lane*32768          // keys
  s_buffer_load_dwordx16 s[32:47], s[0:3], s29
  s_add_u32 s29, s29, 64
  s_waitcnt lgkmcnt(0)
  v_mov_b32 v5, s27
  v_add_f32 v5, s24, v5                   // x = alpha + bias
  v_mul_f32 v6, 0x3fb8aa3b, v5
  v_exp_f32 v6, v6
  v_add_f32 v6, 1.0, v6
  v_log_f32 v6, v6
  v_mul_f32 v6, 0x3f317218, v6            // ln(1 + exp(x))
  v_cmp_lt_f32 vcc, 20.0, v5
  v_cndmask_b32 v6, v6, v5, vcc
  v_mul_f32 v6, s23, v6                   // a * softplus
  v_mul_f32 v6, 0x3fb8aa3b, v6
  v_exp_f32 v6, v6                        // decay
  v_mov_b32 v7, s28
  v_mul_f32 v7, 0xbfb8aa3b, v7
  v_exp_f32 v7, v7
  v_add_f32 v7, 1.0, v7
  v_rcp_f32 v7, v7                        // beta's sigmoid
  v_mov_b32 v8, 0                         // key S
  s_waitcnt vmcnt(0) & expcnt(0)          // S is here; the last token's stores have read it
  .set j, 0
  .rept 8
  s_waitcnt lgkmcnt(0)
    .if j < 7
  s_buffer_load_dwordx16 s[48-(j%2)*16:63-(j%2)*16], s[0:3], s29    // the next keys, into the other buffer
  s_add_u32 s29, s29, 64
    .endif
    .set i, 0
    .rept 16
  v_mul_f32 v[16+j*16+i], v[16+j*16+i], v6
  v_mac_f32 v8, s[32+(j%2)*16+i], v[16+j*16+i]
    .set i, i + 1
    .endr
  .set j, j + 1
  .endr
  v_sub_f32 v4, v4, v8
  v_mul_f32 v4, v4, v7                    // delta
  // S += key delta; out = query S. Keys and queries, 16 of each, two buffers of them.
  s_add_u32 s29, s16, lane*32768
  s_add_u32 s30, s15, lane*32768
.macro chunk into
  s_buffer_load_dwordx16 s[\into:\into+15], s[0:3], s29
  s_buffer_load_dwordx16 s[\into+16:\into+31], s[0:3], s30
  s_add_u32 s29, s29, 64
  s_add_u32 s30, s30, 64
.endm
  chunk 32
  v_mov_b32 v9, 0
  .set j, 0
  .rept 8
  s_waitcnt lgkmcnt(0)
    .if j < 7
      .if j % 2 == 0
  chunk 64
      .else
  chunk 32
      .endif
    .endif
    .set i, 0
    .rept 16
      .if j % 2 == 0
  v_mac_f32 v[16+j*16+i], s[32+i], v4
  v_mac_f32 v9, s[48+i], v[16+j*16+i]
      .else
  v_mac_f32 v[16+j*16+i], s[64+i], v4
  v_mac_f32 v9, s[80+i], v[16+j*16+i]
      .endif
    .set i, i + 1
    .endr
  .set j, j + 1
  .endr
.purgem chunk
  v_mul_f32 v9, 0x3db504f3, v9            // 1 / sqrt(128)
  s_add_u32 s26, s9, lane*32768
  buffer_store_dword v9, v3, s[0:3], s26 offen
  s_add_u32 s22, s22, 1
  s_sub_u32 s31, s22, SLOTS
  s_cmp_lt_u32 s22, SLOTS
  s_cselect_b32 s22, s22, s31
  s_mul_i32 s25, s22, SLOT_BYTES
  s_add_u32 s25, s25, s7
  .set c, 0
  .rept 32
  buffer_store_dwordx4 v[16+c*4:19+c*4], v2, s[0:3], s25 offen offset:(c%2)*2048
    .if c % 2 == 1
  s_add_u32 s25, s25, 4096
    .endif
  .set c, c + 1
  .endr
  .set lane, lane + 1
  .endr
  s_endpgm
