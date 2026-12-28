// Bonsai: add a layer's step to the running vector and normalize it: x += y * scale, a = x / rms(x) * weight.
// 4,096 floats a vector. One group of 256 threads (4 waves) a vector, group y = vector k. 1 KB local memory.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = x (read and written), s5 = y, s6 = weight,
// s7 = a, s8 = max slots of y's input: the largest |value| hadamard.s found, at s8 + k * 512 + 128; y is
// multiplied by it / TOP (sliced_group.s leaves that to its reader). Symbols: STRIDE (x, a), YSTRIDE, INV_TOP
// (1 / TOP as float bits), NOADD (only normalize; y not read). 24 VGPRs, 24 SGPRs.
.ifndef STRIDE
  .set STRIDE, 32768
.endif
.ifndef YSTRIDE
  .set YSTRIDE, 32768
.endif
.ifndef INV_TOP
  .set INV_TOP, 0x3c820821
.endif
  s_mov_b32 m0, -1
  s_mul_i32 s11, s10, STRIDE
  s_add_u32 s4, s4, s11
  s_add_u32 s7, s7, s11
.ifndef NOADD
  s_mul_i32 s11, s10, YSTRIDE
  s_add_u32 s5, s5, s11
  s_mul_i32 s11, s10, 512
  s_add_u32 s8, s8, s11
  s_add_u32 s8, s8, 128
  s_buffer_load_dword s12, s[0:3], s8
.endif
  v_lshlrev_b32 v1, 6, v0                 // thread t takes values 16t .. 16t + 15
  .set i, 0
  .rept 4
  buffer_load_dwordx4 v[8+i*4:11+i*4], v1, s[0:3], s4 offen offset:i*16 glc
  .set i, i + 1
  .endr
.ifndef NOADD
  s_waitcnt lgkmcnt(0)
  v_mov_b32 v2, s12
  v_mul_f32 v2, INV_TOP, v2
  .set i, 0
  .rept 4
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s5 offen offset:i*16 glc
  s_waitcnt vmcnt(0)
  v_mac_f32 v[8+i*4], v4, v2
  v_mac_f32 v[9+i*4], v5, v2
  v_mac_f32 v[10+i*4], v6, v2
  v_mac_f32 v[11+i*4], v7, v2
  .set i, i + 1
  .endr
  .set i, 0
  .rept 4
  buffer_store_dwordx4 v[8+i*4:11+i*4], v1, s[0:3], s4 offen offset:i*16
  .set i, i + 1
  .endr
.else
  s_waitcnt vmcnt(0)
.endif
  v_mov_b32 v3, 0
  .set i, 0
  .rept 16
  v_mac_f32 v3, v[8+i], v[8+i]
  .set i, i + 1
  .endr
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v4, v3 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_add_f32 v3, v3, v4
  .endr
  v_readlane_b32 s13, v3, 32
  v_add_f32 v3, s13, v3                   // lane 0 of the wave: its 1,024 squares
  v_lshrrev_b32 v4, 6, v0                 // wave
  v_lshlrev_b32 v4, 2, v4
  s_mov_b64 s[16:17], exec
  s_mov_b64 exec, 1
  ds_write_b32 v4, v3
  s_mov_b64 exec, s[16:17]
  s_waitcnt lgkmcnt(0) & expcnt(0)
  s_barrier
  v_mov_b32 v4, 0
  ds_read2_b32 v[5:6], v4 offset0:0 offset1:1
  ds_read2_b32 v[3:4], v4 offset0:2 offset1:3
  s_waitcnt lgkmcnt(0)
  v_add_f32 v5, v5, v6
  v_add_f32 v5, v5, v3
  v_add_f32 v5, v5, v4
  v_mul_f32 v5, 0x39800000, v5            // / 4,096
  v_add_f32 v5, 0x358637bd, v5            // eps 1e-6
  v_rsq_f32 v2, v5
  .set i, 0
  .rept 4
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s6 offen offset:i*16
  .irp c, 8, 9, 10, 11
  v_mul_f32 v[\c+i*4], v[\c+i*4], v2
  .endr
  s_waitcnt vmcnt(0)
  v_mul_f32 v[8+i*4], v[8+i*4], v4
  v_mul_f32 v[9+i*4], v[9+i*4], v5
  v_mul_f32 v[10+i*4], v[10+i*4], v6
  v_mul_f32 v[11+i*4], v[11+i*4], v7
  buffer_store_dwordx4 v[8+i*4:11+i*4], v1, s[0:3], s7 offen offset:i*16
  .set i, i + 1
  .endr
  s_endpgm
