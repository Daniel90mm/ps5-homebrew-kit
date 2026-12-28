// Bonsai's ssm_alpha and ssm_beta: 64 rows of 4,096 floats (alpha's 32, then beta's) times one vector. Each of
// 16 waves (group x, after 3 user values) takes 256 columns and writes 64 partial sums; hsum.s with SEG=16 adds them in order.
// W is kept as [column / 4][64 rows][4 columns]. Thread r = row r. Group y = vector k.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = W, s5 = x (vector k at + k * 32,768), s6 = parts
// (vector k at + k * 4,096; segment s at + s * 256). 40 VGPRs, 64 SGPRs.
  s_lshl_b32 s10, s7, 10                  // 256 columns, in bytes of x
  s_mul_i32 s11, s8, 32768
  s_add_u32 s5, s5, s11
  s_add_u32 s5, s5, s10
  s_lshl_b32 s10, s7, 16                  // 64 blocks of 1,024 bytes
  s_add_u32 s4, s4, s10
  s_lshl_b32 s10, s8, 12
  s_add_u32 s6, s6, s10
  s_lshl_b32 s10, s7, 8
  s_add_u32 s6, s6, s10
  v_lshlrev_b32 v1, 4, v0                 // row * 16
  v_mov_b32 v2, 0
// Two buffers: 16 columns of x in SGPRs and of W in VGPRs each.
.macro load into, vreg
  s_buffer_load_dwordx16 s[\into:\into+15], s[0:3], s5
  s_add_u32 s5, s5, 64
  .set c, 0
  .rept 4
  buffer_load_dwordx4 v[\vreg+c*4:\vreg+c*4+3], v1, s[0:3], s4 offen offset:c*1024
  .set c, c + 1
  .endr
  s_add_u32 s4, s4, 4096
.endm
.macro add from, vreg
  .set i, 0
  .rept 16
  v_mac_f32 v2, s[\from+i], v[\vreg+i]
  .set i, i + 1
  .endr
.endm
  load 16, 8
  .set n, 0
  .rept 8
  s_waitcnt vmcnt(0) & lgkmcnt(0)
  load 32, 24
  add 16, 8
  s_waitcnt vmcnt(0) & lgkmcnt(0)
    .if n < 7
  load 16, 8
    .endif
  add 32, 24
  .set n, n + 1
  .endr
  v_lshlrev_b32 v1, 2, v0
  buffer_store_dword v2, v1, s[0:3], s6 offen
  s_endpgm
