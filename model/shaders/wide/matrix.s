// Ternary matrix times 16 vectors: sliced_group.s's rows, sums and scales, float for float, but its weights are used on
// bytes, 4 products an instruction, because with many vectors a pass the arithmetic is the limit and not the memory.
//
// v_msad_u8 adds |x - r| over the 4 bytes whose r is not 0. Here x is the number + 64, so 1 .. 127, and r is 1 for a
// weight of 1 (number + 63), 0x80 for -1 (64 - number) and 0 for 0. So a group's sum is too high by 63 for each 1 and
// 64 for each -1, the same for every vector; it is taken off as a whole number before the scale.
//
// Symbols: GROUPS (columns / 128), SEG (waves a tile of 64 rows is split into), OUT_STRIDE. 16 vectors, always.
// x (bytes.s): a word of 32 columns is 512 bytes, [half h][vector][r % 4] dwords; the dword for r = 4h + (r % 4) has the
// columns r, 8 + r, 16 + r and 24 + r of the word.
// Weights: group_pack.py. User data: s[0:3] = all GPU memory, then byte offsets as in sliced_group.s: s4 = weights,
// s5 = output (vector k at + k * OUT_STRIDE, segment s at + s * rows * 4), s6 = x, s7 = rows / 64. s8 = which 64 rows
// (group x), s9 = segment (group y), v0 = thread. 84 SGPRs, 64 VGPRs.
  .set PERIODS, GROUPS / 5
  .set REST, GROUPS % 5
  .set UNITS, (4*REST + 4) / 5
  .set SCALES, (REST + 1) / 2
  .set PERIOD_BYTES, 64 * 140
  .set TILE_BYTES, PERIODS*PERIOD_BYTES + 64*(UNITS*32 + SCALES*4)
  .set SEG_PERIODS, (PERIODS + SEG - 1) / SEG
.if (SEG - 1) * SEG_PERIODS > PERIODS
  .error "too many segments for these GROUPS"
.endif

  s_mul_i32 s13, s8, TILE_BYTES
  s_add_u32 s13, s4, s13                 // weights: this tile
  s_mul_i32 s11, s9, SEG_PERIODS * PERIOD_BYTES
  s_add_u32 s13, s13, s11
  s_mul_i32 s12, s9, SEG_PERIODS * 20 * 512
  s_add_u32 s12, s6, s12                 // x: this segment's first word
  s_mul_i32 s10, s9, SEG_PERIODS
  s_sub_u32 s10, PERIODS, s10
  s_min_i32 s10, s10, SEG_PERIODS        // periods in this segment
  s_mov_b32 s16, 0x81818181              // the two bits of r
  s_mov_b32 s17, 0x55555555
  v_lshlrev_b32 v1, 4, v0                // a row in a block of weights
  v_mul_u32_u24 v2, 12, v0               // a row in the scales
  .set k, 0
  .rept 16
  v_mov_b32 v[48+k], 0
  .set k, k + 1
  .endr

// The next 32 dwords of x (8 vectors, 4 each) into buffer 0 or 1.
.macro x_load buffer
  s_buffer_load_dwordx16 s[20+\buffer*32:35+\buffer*32], s[0:3], s12
  s_add_u32 s12, s12, 64
  s_buffer_load_dwordx16 s[36+\buffer*32:51+\buffer*32], s[0:3], s12
  s_add_u32 s12, s12, 64
.endm

// Unit u's 8 dwords into v4..v11. base: the SGPR with the period's address.
.macro w_load u, base
  buffer_load_dwordx4 v[4:7], v1, s[0:3], \base offen offset:(\u%2)*2048
  buffer_load_dwordx4 v[8:11], v1, s[0:3], \base offen offset:(\u%2)*2048+1024
.endm

// UNPACK: here bonsai_prompt.py puts the macros pair and unpack of sliced_group.s: P of 5 words in v20.., M in v25..
// Word w (0..4) of the unit unpacked, group j of the period: 16 vectors' sums, and at a group's last word their scale.
.macro word w, j, first, last
  .if \first
  v_bcnt_u32_b32 v3, v[20+\w], 0         // how many weights are 1 and -1
  v_bcnt_u32_b32 v47, v[25+\w], 0
  .else
  v_bcnt_u32_b32 v3, v[20+\w], v3
  v_bcnt_u32_b32 v47, v[25+\w], v47
  .endif
  // Bit 0 of each byte of r is column 8i + r's 1, bit 7 its -1: the -1s 7 columns up, then every other bit of each.
  v_alignbit_b32 v32, v[25+\w], v[25+\w], 25
  v_bfi_b32 v30, s17, v[20+\w], v32      // for even r
  v_bfi_b32 v31, s17, v32, v[20+\w]      // for odd r
  .set c, 0                              // which 32 dwords of x: half c / 2, vectors 8 * (c % 2) ..
  .rept 4
    .if c % 2 == 0
      .set r, 2 * c
      .rept 4
        .if r == 0
  v_and_b32 v32, s16, v30
        .else
  v_alignbit_b32 v[32+r%4], v[30+r%2], v[30+r%2], r
  v_and_b32 v[32+r%4], s16, v[32+r%4]
        .endif
        .set r, r + 1
      .endr
    .endif
  s_waitcnt lgkmcnt(0)
  x_load %((c + 1) % 2)
    .set r, 0
    .rept 4
      .set k, 0
      .rept 8
        .if \first && c < 2 && r == 0
          .if c % 2 == 0
  v_msad_u8 v[12+k], s[20+(c%2)*32+4*k+r], v[32+r], 0
          .else
  v_msad_u8 v[36+k], s[20+(c%2)*32+4*k+r], v[32+r], 0
          .endif
        .else
          .if c % 2 == 0
  v_msad_u8 v[12+k], s[20+(c%2)*32+4*k+r], v[32+r], v[12+k]
          .else
  v_msad_u8 v[36+k], s[20+(c%2)*32+4*k+r], v[32+r], v[36+k]
          .endif
        .endif
        .set k, k + 1
      .endr
      .set r, r + 1
    .endr
    .set c, c + 1
  .endr
  .if \last
    .if (\j % 2) == 0
  v_cvt_f32_f16 v33, v[44 + \j/2]
    .else
  v_lshrrev_b32 v33, 16, v[44 + \j/2]
  v_cvt_f32_f16 v33, v33
    .endif
  v_mad_u32_u24 v34, v3, 63, 0
  v_mad_u32_u24 v34, v47, 64, v34
    .set k, 0
    .rept 8
  v_sub_i32 v[12+k], vcc, v[12+k], v34
    .set k, k + 1
    .endr
    .set k, 0
    .rept 8
  v_sub_i32 v[36+k], vcc, v[36+k], v34
    .set k, k + 1
    .endr
    .set k, 0
    .rept 8
  v_cvt_f32_i32 v[12+k], v[12+k]
    .set k, k + 1
    .endr
    .set k, 0
    .rept 8
  v_cvt_f32_i32 v[36+k], v[36+k]
    .set k, k + 1
    .endr
    .set k, 0
    .rept 8
  v_mac_f32 v[48+k], v[12+k], v33
    .set k, k + 1
    .endr
    .set k, 0
    .rept 8
  v_mac_f32 v[56+k], v[36+k], v33
    .set k, k + 1
    .endr
  .endif
.endm

// The words of units units, of which the first words are used. The weights of each unit are asked for one unit early.
.macro body units, words
  w_load 0, s13
  .set w_all, 0
  .rept \words
    .if (w_all % 5) == 0
      .set u, w_all / 5
  s_waitcnt vmcnt(0)
  unpack 4
      .if u + 1 < \units
        .if (u + 1) < 2
  w_load %(u+1), s13
        .else
  w_load %(u+1), s14
        .endif
      .endif
    .endif
  word %(w_all % 5), %(w_all / 4), %((w_all % 4) == 0), %((w_all % 4) == 3)
    .set w_all, w_all + 1
  .endr
.endm

.altmacro
  x_load 0
  s_cmp_le_i32 s10, 0
  s_cbranch_scc1 rest
periods:
  s_add_u32 s14, s13, 4096
  s_add_u32 s15, s13, 8192
  buffer_load_dwordx3 v[44:46], v2, s[0:3], s15 offen
  body 4, 20
  s_add_u32 s13, s13, PERIOD_BYTES
  s_sub_u32 s10, s10, 1
  s_cmp_lg_u32 s10, 0
  s_cbranch_scc1 periods
rest:
.if REST > 0
  s_cmp_eq_u32 s9, SEG - 1
  s_cbranch_scc0 done
  s_add_u32 s14, s13, 4096
  s_add_u32 s15, s13, UNITS*2048
  .if SCALES == 2
  v_lshlrev_b32 v2, 3, v0
  buffer_load_dwordx2 v[44:45], v2, s[0:3], s15 offen
  .else
  v_lshlrev_b32 v2, 2, v0
  buffer_load_dword v44, v2, s[0:3], s15 offen
  .endif
  body UNITS, 4*REST
.endif
done:
  s_waitcnt lgkmcnt(0)
  v_lshlrev_b32 v3, 2, v0
  s_lshl_b32 s14, s8, 8
  s_add_u32 s5, s5, s14
  s_mul_i32 s14, s9, s7
  s_lshl_b32 s14, s14, 8
  s_add_u32 s5, s5, s14
  .set k, 0
  .rept 16
  buffer_store_dword v[48+k], v3, s[0:3], s5 offen
  s_add_u32 s5, s5, OUT_STRIDE
  .set k, k + 1
  .endr
  s_endpgm
