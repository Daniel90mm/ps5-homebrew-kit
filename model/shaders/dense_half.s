// Bonsai's ssm_alpha and ssm_beta as dense.s, from weights kept as the upper 16 bits of their floats (the lower
// ones are zero in the model, so the products are the same): 64 rows of 4,096 times one vector, 512 KB read.
// 16 waves (group x) take 256 columns each and write 64 partial sums, one a row; gla_replay.s adds the 16 in order.
// W is kept as [column / 8][64 rows][8 columns]. Thread r = row r. Group y = vector k.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = W, s5 = x (vector k at + k * 32,768), s6 = parts
// (vector k at + k * 4,096; row r at + r * 64, group x's sum at + x * 4). s7, s8 = group. 24 VGPRs, 48 SGPRs.
  s_lshl_b32 s10, s7, 10                  // 256 columns, in bytes of x
  s_lshl_b32 s11, s8, 15
  s_add_u32 s5, s5, s11
  s_add_u32 s5, s5, s10
  s_lshl_b32 s10, s7, 15                  // 32 blocks of 1,024 bytes
  s_add_u32 s4, s4, s10
  s_lshl_b32 s10, s8, 12
  s_add_u32 s6, s6, s10
  s_lshl_b32 s10, s7, 2
  s_add_u32 s6, s6, s10
  v_lshlrev_b32 v1, 4, v0                 // row * 16
  v_mov_b32 v2, 0
// Two buffers: 16 columns of x in SGPRs and of W in VGPRs each.
.macro load into, vreg
  s_buffer_load_dwordx16 s[\into:\into+15], s[0:3], s5
  s_add_u32 s5, s5, 64
  buffer_load_dwordx4 v[\vreg:\vreg+3], v1, s[0:3], s4 offen
  buffer_load_dwordx4 v[\vreg+4:\vreg+7], v1, s[0:3], s4 offen offset:1024
  s_add_u32 s4, s4, 2048
.endm
.macro add from, vreg
  .set i, 0
  .rept 8
  v_lshlrev_b32 v3, 16, v[\vreg+i]
  v_and_b32 v4, 0xffff0000, v[\vreg+i]
  v_mac_f32 v2, s[\from+2*i], v3
  v_mac_f32 v2, s[\from+2*i+1], v4
  .set i, i + 1
  .endr
.endm
  load 16, 8
  .set n, 0
  .rept 8
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  load 32, 16
  add 16, 8
  s_waitcnt vmcnt(0) & lgkmcnt(0)
    .if n < 7
  load 16, 8
    .endif
  add 32, 16
  .set n, n + 1
  .endr
  v_lshlrev_b32 v1, 6, v0
  buffer_store_dword v2, v1, s[0:3], s6 offen
  s_endpgm
