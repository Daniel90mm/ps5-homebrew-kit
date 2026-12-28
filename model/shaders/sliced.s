// Ternary matrix times vector without tables: bit slices and popcounts.
// A weight is two bits, P (+1) and M (-1). 32 columns are handled at once: for bit b of x, the bits
// (x_b ? P : M) are the bits of w * x, because -x is ~x + 1. One v_bfi and one v_bcnt do 32 columns.
// In memory five 32-column words are packed in 8 dwords (243 states in 8 bits, still bit-sliced), so
// a weight costs 1.6 bits and plain logic unpacks it. Trits 0,1 are pair A, 2,3 pair B, 4 is alone.
//   A pair of states a2 a1 a0: 0pq is t0 = p, t1 = q (0 or +); 10q is -,q; 11p is p,-. (-,-) is the escape.
//   c7c6 = trit 4 (M, P), c5..c3 = A, c2..c0 = B, unless c7c6 = 11. Then c5c4 = trit 4; c3 = 0: A is the
//   escape and c2..c0 is B; c3 = 1: B is the escape and c2..c0 is A. If c5c4 = 11 too, both are the
//   escape and c1c0 is trit 4.
// User data: s[0:3] = all GPU memory; the other values are byte offsets into it.
// s4 = weights: blocks of 320 columns, 64 bytes a row; s5 = output (zeroed); s6 = bit planes of x, 10 words
// of 8 bits a block; s7 = rows / 64. s8 = which 64 rows, s9 = block, v0 = thread 0..63.
// With LANES=2..4: that many vectors in one pass over the weights (PAIR is LANES=2). Vector k's bit planes are
// k * 32,768 bytes after the first one's, and its output k * OUT_STRIDE bytes after (default 32,768).
// The bit planes are read into scalar registers CHUNK words at a time, into two buffers in turn, so the next
// chunk is on its way while this one is counted. Scalar registers used: 20 + 16 * CHUNK * LANES (104 at most).
// Vector registers used: 40 + 8 * LANES.
.ifndef OUT_STRIDE
  .set OUT_STRIDE, 32768
.endif
.ifdef PAIR
  .set LANES, 2
.endif
.ifndef LANES
  .set LANES, 1
.endif
.ifndef CHUNK
  .if LANES == 1
    .set CHUNK, 5
  .elseif LANES == 2
    .set CHUNK, 2
  .else
    .set CHUNK, 1
  .endif
.endif
.ifdef SWAP
  s_mov_b32 s10, s8
  s_mov_b32 s8, s9
  s_mov_b32 s9, s10
.endif
  s_mul_i32 s11, s9, 320
  s_add_u32 s6, s6, s11
  s_mul_i32 s11, s9, s7
  s_add_u32 s11, s11, s8
  s_lshl_b32 s11, s11, 12
  s_add_u32 s4, s4, s11
  v_lshlrev_b32 v1, 6, v0
  .set d, 0
  .rept 4
  buffer_load_dwordx4 v[4+d*4:7+d*4], v1, s[0:3], s4 offen offset:d*16
  .set d, d + 1
  .endr

// Chunk j of the 10 words of x, for every vector, into buffer j % 2: s[20 + (j % 2) * 8 * CHUNK * LANES ...],
// vector k's word m of the chunk at (k * CHUNK + m) * 8.
.macro x_load j
  .set x_k, 0
  .rept LANES
    .set x_m, 0
    .rept CHUNK
      .set x_g, \j*CHUNK + x_m
      .set x_at, 20 + (\j % 2)*8*CHUNK*LANES + (x_k*CHUNK + x_m)*8
      .if (x_g < 10) && ((x_m % 2) == 0)
  s_add_u32 s11, s6, x_g*32 + x_k*32768
        .if (x_m + 1 < CHUNK) && (x_g + 1 < 10)
  s_buffer_load_dwordx16 s[x_at:x_at+15], s[0:3], s11
        .else
  s_buffer_load_dwordx8 s[x_at:x_at+7], s[0:3], s11
        .endif
      .endif
      .set x_m, x_m + 1
    .endr
    .set x_k, x_k + 1
  .endr
.endm

  v_mov_b32 v36, 0                 // popcount of M, the same for every vector
  .set r, 0
  .rept 8*LANES
  v_mov_b32 v[40+r], 0             // vector k, bit b: v[40 + 8k + b]
  .set r, r + 1
  .endr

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

  .set g, 0
  .rept 10
    .set j, g / CHUNK
    .if (g % CHUNK) == 0
  s_waitcnt lgkmcnt(0)
      .if j == 0
  x_load 0
  s_waitcnt lgkmcnt(0)
      .endif
      .if (j + 1)*CHUNK < 10
  x_load (j+1)
      .endif
    .endif
    .if (g % 5) == 0
      .if g == 0
  s_waitcnt vmcnt(2)
      .else
  s_waitcnt vmcnt(0)
      .endif
      .set c, 4 + (g / 5)*8
  v_and_b32 v30, v[c+7], v[c+6]           // X: the long form
  v_and_b32 v31, v[c+5], v[c+4]
  v_and_b32 v31, v30, v31                 // Y: both pairs are the escape
  v_bfi_b32 v32, v30, v[c+2], v[c+5]
  v_bfi_b32 v33, v30, v[c+1], v[c+4]
  v_bfi_b32 v34, v30, v[c+0], v[c+3]
  v_bfi_b32 v29, v31, v[c+1], v[c+5]
  v_bfi_b32 v29, v30, v29, v[c+7]
  v_bfi_b32 v24, v31, v[c+0], v[c+4]
  v_bfi_b32 v24, v30, v24, v[c+6]
  v_bfi_b32 v35, v[c+3], v31, v30
  pair 0, v32, v33, v34, v35
  v_bfi_b32 v35, v[c+3], v30, v31
  pair 2, v[c+2], v[c+1], v[c+0], v35
    .endif
    .set w, g % 5
    .set x_at, 20 + (j % 2)*8*CHUNK*LANES + (g % CHUNK)*8
    .set b, 0
    .rept 8
      .set k, 0
      .rept LANES
  v_bfi_b32 v35, s[x_at + k*8*CHUNK + b], v[20+w], v[25+w]
  v_bcnt_u32_b32 v[40+8*k+b], v35, v[40+8*k+b]
        .set k, k + 1
      .endr
      .set b, b + 1
    .endr
  v_bcnt_u32_b32 v36, v[25+w], v36
    .set g, g + 1
  .endr

  s_lshl_b32 s8, s8, 8
  v_lshlrev_b32 v3, 2, v0
  v_add_i32 v3, vcc, s8, v3
  .set k, 0
  .rept LANES
    .set top, 40 + 8*k + 7            // the sum is built here, a register of its own for each store
  v_sub_i32 v[top], vcc, 0, v[top]
    .set b, 6
    .rept 7
  v_mad_i32_i24 v[top], v[top], 2, v[40+8*k+b]
      .set b, b - 1
    .endr
  v_add_i32 v[top], vcc, v[top], v36
    .if k > 0
  s_add_u32 s5, s5, OUT_STRIDE
    .endif
  buffer_atomic_add v[top], v3, s[0:3], s5 offen
    .set k, k + 1
  .endr
  s_endpgm
