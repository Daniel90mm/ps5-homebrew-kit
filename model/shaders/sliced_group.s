// Ternary matrix times vector with a float scale for each row and each 128 columns, bit sliced as sliced.s.
// Row r, vector k: out = sum over groups g, in order, of float(sum over c in g of w[r][c] * x[k][c]) * scale[r][g].
// Everything is added in a fixed order in one thread (or in SEG threads and then by hsum.s), with no atomics,
// so the same input always gives the same bits.
// Symbols: GROUPS (columns / 128), LANES (1 to 3 vectors), PLANES (bits of x, 2 to 8), SEG (waves a tile of 64
// rows is split into), OUT_STRIDE (bytes from one vector's sums to the next's, default 32,768).
//
// x: whole numbers of -(2^(PLANES-1) - 1) .. 2^(PLANES-1) - 1 as bit planes: 32 columns a word, column c in bit
// c % 32 of word c / 32, a word is 8 dwords (dword b holds bit b; dwords from PLANES on are not read).
// Vector k is k * 32,768 bytes after the first.
// Weights (scripts/group_pack.py): tiles of 64 rows, one after the other. A tile is GROUPS / 5 periods of 5
// groups (640 columns, 20 words, 4 units of 5 words) and then the rest. A period is 8 blocks of 64 rows x 4
// dwords (block 2u + h: dwords 4h .. 4h+3 of unit u; a unit's 8 dwords are sliced.s's packing of its 5 words),
// then 64 rows x 3 dwords: the 5 FP16 scales and a zero. The rest, R = GROUPS % 5 groups, is U = ceil(4R / 5)
// units as 2U blocks (words past 4R are zero weights), then 64 rows x ceil(R / 2) dwords of scales.
//
// User data: s[0:3] = all GPU memory; the rest are byte offsets into it. s4 = weights, s5 = output, floats, a row
// each; with SEG > 1 the part of segment s is at output + s * rows * 4, so with LANES > 1 OUT_STRIDE must be at
// least SEG * rows * 4 then, or one vector's parts overwrite the next's. s6 = bit planes, s7 = rows / 64.
// s8 = which 64 rows (group x), s9 = segment (group y), v0 = thread.
// Scalar registers used: 20 + 16 * LANES. Vector registers: 48 + 8 * LANES.
.ifndef OUT_STRIDE
  .set OUT_STRIDE, 32768
.endif
.ifndef LANES
  .set LANES, 1
.endif
.ifndef PLANES
  .set PLANES, 8
.endif
.ifndef SEG
  .set SEG, 1
.endif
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
  s_mul_i32 s12, s9, SEG_PERIODS * 640
  s_add_u32 s12, s6, s12                 // bit planes: this segment's first word
  s_mul_i32 s10, s9, SEG_PERIODS
  s_sub_u32 s10, PERIODS, s10
  s_min_i32 s10, s10, SEG_PERIODS        // periods in this segment
  v_lshlrev_b32 v1, 4, v0                // a row in a block of weights
  v_mul_u32_u24 v2, 12, v0               // a row in the scales
  .set k, 0
  .rept LANES
  v_mov_b32 v[40+k], 0
  .set k, k + 1
  .endr

// Word g's bit planes, for every vector, into buffer g % 2.
.macro x_load buffer
  .set x_k, 0
  .rept LANES
    .if x_k == 0
  s_buffer_load_dwordx8 s[20+\buffer*8*LANES:27+\buffer*8*LANES], s[0:3], s12
    .else
  s_add_u32 s11, s12, x_k*32768
  s_buffer_load_dwordx8 s[20+\buffer*8*LANES+8*x_k:27+\buffer*8*LANES+8*x_k], s[0:3], s11
    .endif
  .set x_k, x_k + 1
  .endr
  s_add_u32 s12, s12, 32
.endm

// Unit u's 8 dwords into v4 (even u) or v12 (odd u). base: the SGPR with the period's address.
.macro w_load u, base
  buffer_load_dwordx4 v[4+(\u%2)*8:7+(\u%2)*8], v1, s[0:3], \base offen offset:(\u%2)*2048
  buffer_load_dwordx4 v[8+(\u%2)*8:11+(\u%2)*8], v1, s[0:3], \base offen offset:(\u%2)*2048+1024
.endm

// v20.. = P, v25.. = M of two trits, from a2 a1 a0 and the escape mask
.macro pair t, a2, a1, a0, esc
  v_and_b32 v[26+\t], \a2, \a1
  v_xor_b32 v[25+\t], \a2, v[26+\t]
  v_bfi_b32 v[20+\t], v[26+\t], \a0, \a1
  v_bfi_b32 v[21+\t], v[26+\t], 0, \a0
  v_or_b32 v[25+\t], \esc, v[25+\t]
  v_or_b32 v[26+\t], \esc, v[26+\t]
  v_bfi_b32 v[20+\t], \esc, 0, v[20+\t]
  v_bfi_b32 v[21+\t], \esc, 0, v[21+\t]
.endm

.macro unpack c
  v_and_b32 v30, v[\c+7], v[\c+6]           // X: the long form
  v_and_b32 v31, v[\c+5], v[\c+4]
  v_and_b32 v31, v30, v31                 // Y: both pairs are the escape
  v_bfi_b32 v32, v30, v[\c+2], v[\c+5]
  v_bfi_b32 v33, v30, v[\c+1], v[\c+4]
  v_bfi_b32 v34, v30, v[\c+0], v[\c+3]
  v_bfi_b32 v29, v31, v[\c+1], v[\c+5]
  v_bfi_b32 v29, v30, v29, v[\c+7]
  v_bfi_b32 v24, v31, v[\c+0], v[\c+4]
  v_bfi_b32 v24, v30, v24, v[\c+6]
  v_bfi_b32 v35, v[\c+3], v31, v30
  pair 0, v32, v33, v34, v35
  v_bfi_b32 v35, v[\c+3], v30, v31
  pair 2, v[\c+2], v[\c+1], v[\c+0], v35
.endm

// Word w (0..4) of the unit unpacked, group j of the period: count, and at a group's last word add it up.
.macro word w, j, first, last
  .set x_at, 20 + (w_all % 2)*8*LANES
  .set k, 0
  .rept LANES
    .set b, 0
    .rept PLANES
  v_bfi_b32 v36, s[x_at + 8*k + b], v[20+\w], v[25+\w]
      .if \first
  v_bcnt_u32_b32 v[48+8*k+b], v36, 0
      .else
  v_bcnt_u32_b32 v[48+8*k+b], v36, v[48+8*k+b]
      .endif
      .set b, b + 1
    .endr
    .set k, k + 1
  .endr
  .if \first
  v_bcnt_u32_b32 v37, v[25+\w], 0       // popcount of M, the same for every vector
  .else
  v_bcnt_u32_b32 v37, v[25+\w], v37
  .endif
  .if \last
    .if (\j % 2) == 0
  v_cvt_f32_f16 v38, v[43 + \j/2]
    .else
  v_lshrrev_b32 v38, 16, v[43 + \j/2]
  v_cvt_f32_f16 v38, v38
    .endif
    .set k, 0
    .rept LANES
  v_sub_i32 v39, vcc, 0, v[48+8*k+PLANES-1]
      .set b, PLANES - 2
      .rept PLANES - 1
  v_mad_i32_i24 v39, v39, 2, v[48+8*k+b]
        .set b, b - 1
      .endr
  v_add_i32 v39, vcc, v39, v37
  v_cvt_f32_i32 v39, v39
  v_mac_f32 v[40+k], v39, v38
      .set k, k + 1
    .endr
  .endif
.endm

// The words of `units` units, of which the first `words` words are used. The x of each word is asked for one
// word early, the weights of each unit one unit early.
.macro body units, words
  w_load 0, s13
  .set w_all, 0
  .rept \words
    .if (w_all % 5) == 0
      .set u, w_all / 5
      .if u + 1 < \units
        .if (u + 1) < 2
  w_load %(u+1), s13
        .else
  w_load %(u+1), s14
        .endif
  s_waitcnt vmcnt(2)
      .else
  s_waitcnt vmcnt(0)
      .endif
  unpack %(4 + (u%2)*8)
    .endif
  s_waitcnt lgkmcnt(0)
  x_load %((w_all + 1) % 2)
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
  buffer_load_dwordx3 v[43:45], v2, s[0:3], s15 offen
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
  s_add_u32 s15, s13, UNITS*2048         // past 4,095, an instruction's own offset is not enough
  .if SCALES == 2
  v_lshlrev_b32 v2, 3, v0
  buffer_load_dwordx2 v[43:44], v2, s[0:3], s15 offen
  .else
  v_lshlrev_b32 v2, 2, v0
  buffer_load_dword v43, v2, s[0:3], s15 offen
  .endif
  body UNITS, 4*REST
.endif
done:
  s_waitcnt lgkmcnt(0)
  v_lshlrev_b32 v3, 2, v0
  s_lshl_b32 s14, s8, 8
  s_add_u32 s5, s5, s14
.if SEG > 1
  s_mul_i32 s14, s9, s7
  s_lshl_b32 s14, s14, 8
  s_add_u32 s5, s5, s14
.endif
  .set k, 0
  .rept LANES
  buffer_store_dword v[40+k], v3, s[0:3], s5 offen
  s_add_u32 s5, s5, OUT_STRIDE
  .set k, k + 1
  .endr
  s_endpgm
