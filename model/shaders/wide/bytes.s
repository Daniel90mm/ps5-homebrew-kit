// A turned vector to the whole numbers matrix.s reads: round(value * TOP / largest) + 64, as pack.s rounds, 4 a dword.
// Group x = 256 columns (8 words), group y = vector. Thread t = the dword with columns 32w + r + 8i, w = t / 8, r = t % 8.
// Out: [word][r / 4][16 vectors][r % 4] dwords. It also zeroes the largest value of the next turn's slot, as pack.s.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = values (vector k at + k * STRIDE), s5 = slots of this turn
// (+ k * 512 + 128), s6 = out, s7 = where to write a zero (+ k * 512). s8, s9 = group. Symbols: STRIDE, TOP.
// 12 VGPRs, 16 SGPRs.
  s_mul_i32 s10, s9, STRIDE
  s_add_u32 s4, s4, s10
  s_lshl_b32 s10, s8, 10
  s_add_u32 s4, s4, s10
  s_lshl_b32 s11, s9, 9
  s_add_u32 s5, s5, s11
  s_add_u32 s7, s7, s11
  v_lshrrev_b32 v1, 3, v0                 // w
  v_and_b32 v2, 7, v0                     // r
  v_lshlrev_b32 v3, 7, v1
  v_lshlrev_b32 v4, 2, v2
  v_add_i32 v3, vcc, v3, v4
  .set i, 0
  .rept 4
  buffer_load_dword v[4+i], v3, s[0:3], s4 offen offset:i*32 glc
  .set i, i + 1
  .endr
  buffer_load_dword v8, off, s[0:3], s5 offset:128 glc
  s_waitcnt vmcnt(0)
  v_rcp_f32 v9, v8
  v_mul_f32 v9, TOP, v9
  // the last column of the four first: its byte starts the packed word
  v_mul_f32 v7, v7, v9
  v_rndne_f32 v7, v7
  v_cvt_i32_f32 v7, v7
  v_add_i32 v7, vcc, 64, v7
  v_and_b32 v7, 0xff, v7
  v_mov_b32 v10, v7
  .set i, 3
  .rept 3
  .set i, i - 1
  v_mul_f32 v[4+i], v[4+i], v9
  v_rndne_f32 v[4+i], v[4+i]
  v_cvt_i32_f32 v[4+i], v[4+i]
  v_add_i32 v[4+i], vcc, 64, v[4+i]
  v_and_b32 v[4+i], 0xff, v[4+i]
  v_lshlrev_b32 v10, 8, v10
  v_or_b32 v10, v10, v[4+i]
  .endr
  s_lshl_b32 s10, s8, 12                  // 8 words of 512 bytes
  s_add_u32 s6, s6, s10
  s_lshl_b32 s10, s9, 4
  s_add_u32 s6, s6, s10
  v_lshlrev_b32 v3, 9, v1
  v_lshrrev_b32 v4, 2, v2
  v_lshlrev_b32 v4, 8, v4
  v_add_i32 v3, vcc, v3, v4
  v_and_b32 v4, 3, v2
  v_lshlrev_b32 v4, 2, v4
  v_add_i32 v3, vcc, v3, v4
  buffer_store_dword v10, v3, s[0:3], s6 offen
  s_cmp_eq_u32 s8, 0
  s_cbranch_scc0 done
  s_mov_b64 exec, 1
  v_mov_b32 v11, 0
  buffer_store_dword v11, off, s[0:3], s7
done:
  s_endpgm
