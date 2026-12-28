// Bonsai's gated linear attention, gla.s with the same results but far less memory written: the state S of a head,
// [128 keys][128 values], is not stored after every token. What changed it is kept instead, by position: the keys
// (mix_parts.s), delta, and decay, 0.5 MB a layer for 16 positions. A pass reads S as it was at position "base",
// repeats the updates of the positions since, in the same order and so with the same bits, and goes on with its
// own LANES tokens. Once FOLD or more updates wait, it also writes S after them back, as the new base: all of them
// are of tokens that count, because the position only moves over those. A rejected token's update is written over.
// For each token: S *= decay; S += key (value - key S) beta; out = query S / sqrt(128).
// decay = exp(a softplus(alpha + bias)), beta = sigmoid(beta).
// Thread = one value column, its 128 numbers in registers. The state is kept as [key / 4][128 values][4 keys],
// 64 KB; head h at + h * 65,536. Group x = head * 2 + half of the values (64). Value head h reads key head h % 16.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = mix_parts.s's out (token k at + k * 32,768),
// s5 = dense_half.s's sums (token k at + k * 4,096; 64 rows of 16), s6 = 32 floats a, then 32 floats bias,
// s7 = state, s8 = the word with position p, s9 = out, 32 heads x 128 floats (token k at + k * 32,768),
// s10 = updates: [position % 16] of 32,768 bytes: keys 8,192, delta 16,384, decay of each group 256; after
// them, at + 524,288, each group's base. Those must be zero at the start of a text, with the state.
// Symbols: LANES 1..3, FOLD (at most FOLD + 2 updates wait, and with this pass's own they must fit in 16).
// 144 VGPRs, 100 SGPRs.
.ifndef LANES
  .set LANES, 1
.endif
.ifndef FOLD
  .set FOLD, 4
.endif
  .set MOST, FOLD - 1 + 3                 // most updates that can wait: any pass moves on by 3 at most
  s_lshr_b32 s12, s11, 1                  // value head h
  s_and_b32 s13, s11, 1
  s_lshl_b32 s13, s13, 6
  v_add_i32 v1, vcc, s13, v0              // value column
  v_lshlrev_b32 v2, 4, v1                 // * 16: its place in a chunk of the state
  v_lshlrev_b32 v3, 2, v1                 // * 4
  s_and_b32 s13, s12, 15
  s_lshl_b32 s13, s13, 9                  // key head h % 16: 512 bytes of q and of k
  s_lshl_b32 s14, s12, 9                  // value head h: 512 bytes of v and delta
  s_add_u32 s15, s4, s13                  // q
  s_add_u32 s16, s15, 8192                // k
  s_add_u32 s17, s4, s14
  s_add_u32 s17, s17, 16384               // v
  s_add_u32 s9, s9, s14
  s_add_u32 s18, s10, s13                 // the updates' keys
  s_add_u32 s19, s10, s14
  s_add_u32 s19, s19, 8192                // their deltas
  s_lshl_b32 s20, s11, 2
  s_add_u32 s20, s20, s10
  s_add_u32 s21, s20, 524288              // this group's base
  s_add_u32 s20, s20, 24576               // the updates' decays
  s_lshl_b32 s22, s12, 6
  s_add_u32 s5, s5, s22                   // alpha's 16 sums; beta's are 2,048 bytes on
  s_lshl_b32 s22, s12, 16
  s_add_u32 s7, s7, s22                   // this head's state
  s_lshl_b32 s22, s12, 2
  s_add_u32 s22, s22, s6                  // a; bias is 128 bytes on
  s_buffer_load_dword s23, s[0:3], s22
  s_add_u32 s22, s22, 128
  s_buffer_load_dword s24, s[0:3], s22
  s_buffer_load_dword s25, s[0:3], s8     // p
  s_buffer_load_dword s26, s[0:3], s21    // base
  s_mov_b32 s27, s7
  .set c, 0
  .rept 32
  buffer_load_dwordx4 v[16+c*4:19+c*4], v2, s[0:3], s27 offen offset:(c%2)*2048 glc
    .if c % 2 == 1
  s_add_u32 s27, s27, 4096
    .endif
  .set c, c + 1
  .endr
  s_waitcnt lgkmcnt(0)
  s_sub_u32 s27, s25, s26                 // updates to repeat
  s_cmp_ge_u32 s27, FOLD
  s_cselect_b32 s28, 1, 0                 // store the state after them?
  s_cmp_gt_u32 s27, MOST                  // cannot be, unless the position was set by hand: take S as it is
  s_cselect_b32 s27, 0, s27
.macro update                             // asks for update s26's delta, decay and first keys
  s_and_b32 s29, s26, 15
  s_lshl_b32 s29, s29, 15
  s_add_u32 s30, s29, s19
  buffer_load_dword v4, v3, s[0:3], s30 offen glc
  s_add_u32 s30, s29, s20
  buffer_load_dword v6, off, s[0:3], s30 glc
  s_add_u32 s29, s29, s18
  s_buffer_load_dwordx16 s[32:47], s[0:3], s29
  s_add_u32 s29, s29, 64
.endm
  s_cmp_eq_u32 s27, 0
  s_cbranch_scc1 repeated
repeat:
  update
  s_waitcnt vmcnt(0)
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
  v_mac_f32 v[16+j*16+i], s[32+(j%2)*16+i], v4
    .set i, i + 1
    .endr
  .set j, j + 1
  .endr
  s_add_u32 s26, s26, 1
  s_sub_u32 s27, s27, 1
  s_cmp_lg_u32 s27, 0
  s_cbranch_scc1 repeat
repeated:
  s_cmp_eq_u32 s28, 0
  s_cbranch_scc1 kept
  s_waitcnt vmcnt(0)
  .set c, 0
  .rept 32
  buffer_store_dwordx4 v[16+c*4:19+c*4], v2, s[0:3], s7 offen offset:(c%2)*2048
    .if c % 2 == 1
  s_add_u32 s7, s7, 4096
    .endif
  .set c, c + 1
  .endr
  v_mov_b32 v10, s25
  s_mov_b64 s[30:31], exec
  s_mov_b64 exec, 1
  buffer_store_dword v10, off, s[0:3], s21
  s_mov_b64 exec, s[30:31]
kept:
  .set lane, 0
  .rept LANES
  // this token's numbers
  s_waitcnt expcnt(0)                     // the last token's stores have read theirs
  s_add_u32 s26, s17, lane*32768
  buffer_load_dword v4, v3, s[0:3], s26 offen glc      // value
  s_add_u32 s26, s5, lane*4096
  s_buffer_load_dwordx16 s[64:79], s[0:3], s26    // alpha
  s_add_u32 s26, s26, 2048
  s_buffer_load_dwordx16 s[80:95], s[0:3], s26    // beta
  s_add_u32 s29, s16, lane*32768          // keys
  s_buffer_load_dwordx16 s[32:47], s[0:3], s29
  s_add_u32 s29, s29, 64
  s_waitcnt lgkmcnt(0)
  v_mov_b32 v5, s64
  v_mov_b32 v7, s80
  .set i, 1
  .rept 15
  v_add_f32 v5, s[64+i], v5
  v_add_f32 v7, s[80+i], v7
  .set i, i + 1
  .endr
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
  v_mul_f32 v7, 0xbfb8aa3b, v7
  v_exp_f32 v7, v7
  v_add_f32 v7, 1.0, v7
  v_rcp_f32 v7, v7                        // beta's sigmoid
  v_mov_b32 v8, 0                         // key S
  s_waitcnt vmcnt(0)
  .set j, 0
  .rept 8
  s_waitcnt lgkmcnt(0)
    .if j < 7
  s_buffer_load_dwordx16 s[48-(j%2)*16:63-(j%2)*16], s[0:3], s29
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
  s_add_u32 s26, s25, lane                // kept for the passes after this one
  s_and_b32 s26, s26, 15
  s_lshl_b32 s26, s26, 15
  s_add_u32 s27, s26, s19
  buffer_store_dword v4, v3, s[0:3], s27 offen
  s_add_u32 s27, s26, s20
  s_mov_b64 s[30:31], exec
  s_mov_b64 exec, 1
  buffer_store_dword v6, off, s[0:3], s27
  s_mov_b64 exec, s[30:31]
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
  v_mac_f32 v[16+j*16+i], s[32+(j%2)*32+i], v4
  v_mac_f32 v9, s[48+(j%2)*32+i], v[16+j*16+i]
    .set i, i + 1
    .endr
  .set j, j + 1
  .endr
  .purgem chunk
  v_mul_f32 v9, 0x3db504f3, v9            // / sqrt(128)
  s_add_u32 s26, s9, lane*32768
  buffer_store_dword v9, v3, s[0:3], s26 offen
  .set lane, lane + 1
  .endr
  s_endpgm
