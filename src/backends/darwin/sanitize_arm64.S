#if defined(__APPLE__) && defined(__aarch64__)

// Both routines copy samples while replacing every non-finite value with +0.0. A sample is kept
// when |infinity| > |sample|, which is false for infinities and for NaNs, so a single FACGT yields
// the mask. Reads and writes never extend past the last addressed frame.

  .text

// void ae_sanitize_gather(const float *source, size_t stride, float *destination, size_t frames)
  .globl _ae_sanitize_gather
  .private_extern _ae_sanitize_gather
  .p2align 4
_ae_sanitize_gather:
  .cfi_startproc
  cbz x3, Lgather_done
  mov w8, #0x7f800000
  dup v16.4s, w8
  cmp x1, #1
  b.eq Lunit
  lsl x1, x1, #2

Lgather_blocks:
  subs x3, x3, #4
  b.lo Lgather_tail
  add x9, x0, x1
  add x10, x9, x1
  add x11, x10, x1
  lsl x12, x1, #2
Lgather_block:
  ld1r {v0.4s}, [x0], x12
  ld1 {v0.s}[1], [x9], x12
  ld1 {v0.s}[2], [x10], x12
  ld1 {v0.s}[3], [x11], x12
  facgt v4.4s, v16.4s, v0.4s
  and v0.16b, v0.16b, v4.16b
  str q0, [x2], #16
  subs x3, x3, #4
  b.hs Lgather_block
Lgather_tail:
  adds x3, x3, #4
  b.eq Lgather_done
Lgather_single:
  ldr s0, [x0]
  add x0, x0, x1
  facgt s4, s16, s0
  and v0.8b, v0.8b, v4.8b
  str s0, [x2], #4
  subs x3, x3, #1
  b.ne Lgather_single
Lgather_done:
  ret

  // x0 = source, x2 = destination, x3 = frames (non-zero), v16 = infinity
  .p2align 4
Lunit:
  subs x3, x3, #16
  b.lo Lunit_quads
Lunit_block:
  ldp q0, q1, [x0]
  ldp q2, q3, [x0, #32]
  add x0, x0, #64
  facgt v4.4s, v16.4s, v0.4s
  facgt v5.4s, v16.4s, v1.4s
  facgt v6.4s, v16.4s, v2.4s
  facgt v7.4s, v16.4s, v3.4s
  and v0.16b, v0.16b, v4.16b
  and v1.16b, v1.16b, v5.16b
  and v2.16b, v2.16b, v6.16b
  and v3.16b, v3.16b, v7.16b
  stp q0, q1, [x2]
  stp q2, q3, [x2, #32]
  add x2, x2, #64
  subs x3, x3, #16
  b.hs Lunit_block
Lunit_quads:
  adds x3, x3, #12
  b.lo Lunit_tail
Lunit_quad:
  ldr q0, [x0], #16
  facgt v4.4s, v16.4s, v0.4s
  and v0.16b, v0.16b, v4.16b
  str q0, [x2], #16
  subs x3, x3, #4
  b.hs Lunit_quad
Lunit_tail:
  adds x3, x3, #4
  b.eq Lunit_done
Lunit_single:
  ldr s0, [x0], #4
  facgt s4, s16, s0
  and v0.8b, v0.8b, v4.8b
  str s0, [x2], #4
  subs x3, x3, #1
  b.ne Lunit_single
Lunit_done:
  ret
  .cfi_endproc

// void ae_sanitize_scatter(const float *source, float *destination, size_t stride, size_t frames)
  .globl _ae_sanitize_scatter
  .private_extern _ae_sanitize_scatter
  .p2align 4
_ae_sanitize_scatter:
  .cfi_startproc
  cbz x3, Lscatter_done
  mov w8, #0x7f800000
  dup v16.4s, w8
  cmp x2, #1
  b.ne Lscatter_strided
  mov x2, x1
  b Lunit
Lscatter_strided:
  lsl x2, x2, #2
  subs x3, x3, #4
  b.lo Lscatter_tail
  add x9, x1, x2
  add x10, x9, x2
  add x11, x10, x2
  lsl x12, x2, #2
Lscatter_block:
  ldr q0, [x0], #16
  facgt v4.4s, v16.4s, v0.4s
  and v0.16b, v0.16b, v4.16b
  st1 {v0.s}[0], [x1], x12
  st1 {v0.s}[1], [x9], x12
  st1 {v0.s}[2], [x10], x12
  st1 {v0.s}[3], [x11], x12
  subs x3, x3, #4
  b.hs Lscatter_block
Lscatter_tail:
  adds x3, x3, #4
  b.eq Lscatter_done
Lscatter_single:
  ldr s0, [x0], #4
  facgt s4, s16, s0
  and v0.8b, v0.8b, v4.8b
  str s0, [x1]
  add x1, x1, x2
  subs x3, x3, #1
  b.ne Lscatter_single
Lscatter_done:
  ret
  .cfi_endproc

#endif
