// Copies 4,096 bytes a group as they are: apps/mind/engine.h keeps what the model has read with it.
// User data: s[0:3] = all GPU memory, then byte offsets: s4 = from, s5 = to. Group x = which 4,096 bytes.
// No loop: it cannot run on. 20 VGPRs, 16 SGPRs.
  s_lshl_b32 s8, s6, 12
  s_add_u32 s4, s4, s8
  s_add_u32 s5, s5, s8
  v_lshlrev_b32 v1, 4, v0
  buffer_load_dwordx4 v[4:7], v1, s[0:3], s4 offen glc
  buffer_load_dwordx4 v[8:11], v1, s[0:3], s4 offen offset:1024 glc
  buffer_load_dwordx4 v[12:15], v1, s[0:3], s4 offen offset:2048 glc
  buffer_load_dwordx4 v[16:19], v1, s[0:3], s4 offen offset:3072 glc
  s_waitcnt vmcnt(0)
  buffer_store_dwordx4 v[4:7], v1, s[0:3], s5 offen
  buffer_store_dwordx4 v[8:11], v1, s[0:3], s5 offen offset:1024
  buffer_store_dwordx4 v[12:15], v1, s[0:3], s5 offen offset:2048
  buffer_store_dwordx4 v[16:19], v1, s[0:3], s5 offen offset:3072
  s_endpgm
