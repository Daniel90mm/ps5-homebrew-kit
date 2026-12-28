// The token with the highest score: "best" (8 bytes a lane: token, sortable score) is the largest over all rows,
// by atomic max, so best must be zero before (next.s, accept.s and next_lanes.s clear it). Of equal scores the
// highest token wins. Thread = 8 rows, one atomic a wave. Group x = which 512 rows, group y = lane k.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = scores (floats, lane k at + k * STRIDE), s5 = best.
// Symbol STRIDE. 16 VGPRs, 16 SGPRs.
.ifndef STRIDE
  .set STRIDE, 0x100000
.endif
  s_mov_b32 m0, -1
  s_mul_i32 s8, s7, STRIDE
  s_add_u32 s4, s4, s8
  s_lshl_b32 s8, s7, 3
  s_add_u32 s5, s5, s8
  s_lshl_b32 s8, s6, 9
  v_lshlrev_b32 v1, 3, v0
  v_add_i32 v1, vcc, s8, v1               // the thread's first row
  v_lshlrev_b32 v2, 2, v1
  buffer_load_dwordx4 v[8:11], v2, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[12:15], v2, s[0:3], s4 offen offset:16 glc
  s_waitcnt vmcnt(0)
  v_mov_b32 v3, 0                         // key
  v_mov_b32 v4, 0                         // row
  .set i, 0
  .rept 8
  v_ashrrev_i32 v5, 31, v[8+i]            // a number that sorts like the float
  v_or_b32 v5, 0x80000000, v5
  v_xor_b32 v5, v5, v[8+i]
  v_add_i32 v6, vcc, i, v1
  v_cmp_ge_u32 vcc, v5, v3
  v_cndmask_b32 v3, v3, v5, vcc
  v_cndmask_b32 v4, v4, v6, vcc
  .set i, i + 1
  .endr
  v_mov_b32 v5, v3
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v6, v5 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_u32 v5, v5, v6
  .endr
  v_readlane_b32 s9, v5, 32
  v_max_u32 v5, s9, v5                    // lanes 0..31: the wave's largest
  v_readlane_b32 s9, v5, 0
  v_cmp_eq_u32 vcc, s9, v3
  s_and_b64 exec, exec, vcc
  s_cbranch_execz done
  v_mov_b32 v7, v3
  v_mov_b32 v6, v4
  buffer_atomic_umax_x2 v[6:7], off, s[0:3], s5
done:
  s_endpgm
