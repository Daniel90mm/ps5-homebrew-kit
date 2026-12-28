// Walsh-Hadamard transform of 4,096 floats: out = H (sign * x) / 64, H in Sylvester's order.
// Added in the order of llama.cpp's loop (strides 1, 2, 4 .. 2,048), so numpy can repeat it bit for bit.
// A group of 256 threads (4 waves). A value's number is 12 bits: a, b, c, 4 bits each. A thread holds 16 values,
// first those of one (a, b) and does strides 1..8 among its registers, then, after local memory turned them,
// those of one (a, c) for strides 16..128, then of one (b, c) for strides 256..2,048.
// Group x = which 4,096 (12,288 values are 3 blocks), group y = which vector. 16 KB local memory.
// User data: s[0:3] = all GPU memory; the rest are byte offsets into it. s4 = input, s5 = signs (floats, for all
// blocks; not read with NOSIGNS), s6 = output, s7 = where the largest |out| goes (buffer_atomic_umax at +128, as
// reduce.s writes it; vector k's slot is k * 512 on). Symbol STRIDE: bytes from one vector to the next.
// Vector registers: 48. Scalar registers: 16.
.ifndef STRIDE
  .set STRIDE, 32768
.endif
  s_mov_b32 m0, -1
  s_lshl_b32 s10, s8, 14                  // this block
  s_mul_i32 s11, s9, STRIDE
  s_add_u32 s11, s11, s10
  s_add_u32 s4, s4, s11
  s_add_u32 s6, s6, s11
  s_add_u32 s5, s5, s10
  v_lshlrev_b32 v1, 6, v0                 // thread t = 16a + b starts at value 16t
  .set i, 0
  .rept 4
  buffer_load_dwordx4 v[8+i*4:11+i*4], v1, s[0:3], s4 offen offset:i*16
.ifndef NOSIGNS
  buffer_load_dwordx4 v[24+i*4:27+i*4], v1, s[0:3], s5 offen offset:i*16
.endif
  .set i, i + 1
  .endr
  s_waitcnt vmcnt(0)
  .set j, 0
  .rept 16
.ifndef NOSIGNS
  v_mul_f32 v[8+j], v[8+j], v[24+j]
.endif
  v_mul_f32 v[8+j], 0x3c800000, v[8+j]    // 1/64
  .set j, j + 1
  .endr

// Butterflies among v8..v23: registers i and i + d.
.macro stages
  .irp d, 1, 2, 4, 8
    .set i, 0
    .rept 16
      .if (i & \d) == 0
  v_sub_f32 v2, v[8+i], v[8+i+\d]
  v_add_f32 v[8+i], v[8+i], v[8+i+\d]
  v_mov_b32 v[8+i+\d], v2
      .endif
    .set i, i + 1
    .endr
  .endr
.endm
// Value 256a + 16b + c is kept at word 256a + 16b + (c ^ ((b + 4a) & 15)): no more than 4 threads meet a bank.
  stages
  v_lshrrev_b32 v3, 4, v0                 // a
  v_and_b32 v4, 15, v0                    // b
  v_lshlrev_b32 v5, 2, v3
  v_add_i32 v5, vcc, v5, v4
  v_and_b32 v5, 15, v5                    // (b + 4a) & 15
  .set j, 0
  .rept 16
  v_xor_b32 v6, j, v5
  v_lshlrev_b32 v6, 2, v6
  v_add_i32 v6, vcc, v6, v1
  ds_write_b32 v6, v[8+j]
  .set j, j + 1
  .endr
  s_waitcnt lgkmcnt(0)
  s_barrier
// Thread 16a + c takes b = 0..15. Where value b is, in v[32+b].
  v_and_b32 v7, 15, v0                    // c
  v_lshlrev_b32 v24, 10, v3               // a * 1,024 bytes
  v_lshlrev_b32 v25, 2, v3
  .set b, 0
  .rept 16
  v_add_i32 v6, vcc, b, v25
  v_and_b32 v6, 15, v6
  v_xor_b32 v6, v6, v7
  v_lshlrev_b32 v6, 2, v6
  v_add_i32 v[32+b], vcc, v6, v24
  ds_read_b32 v[8+b], v[32+b] offset:b*64
  .set b, b + 1
  .endr
  s_waitcnt lgkmcnt(0)
  stages
  .set b, 0
  .rept 16
  ds_write_b32 v[32+b], v[8+b] offset:b*64
  .set b, b + 1
  .endr
  s_waitcnt lgkmcnt(0)
  s_barrier
// Thread 16b + c takes a = 0..15.
  v_lshlrev_b32 v24, 6, v3                // b * 64 bytes; the thread is 16b + c here
  .set a, 0
  .rept 16
  v_add_i32 v6, vcc, a*4, v3
  v_and_b32 v6, 15, v6
  v_xor_b32 v6, v6, v7
  v_lshlrev_b32 v6, 2, v6
  v_add_i32 v6, vcc, v6, v24
  ds_read_b32 v[8+a], v6 offset:a*1024
  .set a, a + 1
  .endr
  s_waitcnt lgkmcnt(0)
  stages
// Thread u now holds coefficients 256a + u.
  v_lshlrev_b32 v3, 2, v0
  v_mov_b32 v4, 0
  .set a, 0
  .rept 16
  buffer_store_dword v[8+a], v3, s[0:3], s6 offen offset:(a % 4)*1024
  v_max_f32 v4, v4, |v[8+a]|
    .if a % 4 == 3
  s_add_u32 s6, s6, 4096
    .endif
  .set a, a + 1
  .endr
  .irp m, 1, 2, 4, 8, 16
  ds_swizzle_b32 v5, v4 offset:0x1f+\m*1024
  s_waitcnt lgkmcnt(0)
  v_max_f32 v4, v4, v5
  .endr
  v_readlane_b32 s12, v4, 32
  s_mov_b64 exec, 1
  v_max_f32 v4, s12, v4
  s_mul_i32 s9, s9, 512
  s_add_u32 s7, s7, s9
  buffer_atomic_umax v4, off, s[0:3], s7 offset:128
  s_endpgm
