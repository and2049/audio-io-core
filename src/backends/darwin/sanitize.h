#ifndef AUDIO_ENGINE_DARWIN_SANITIZE_H
#define AUDIO_ENGINE_DARWIN_SANITIZE_H

#include <cmath>
#include <cstddef>

#if defined(__aarch64__) && defined(__ARM_NEON)
#define AUDIO_ENGINE_SANITIZE_NEON 1
#include <arm_neon.h>
#endif

#if defined(__APPLE__) && defined(__aarch64__)
#define AUDIO_ENGINE_SANITIZE_ASSEMBLY 1
extern "C" {
void ae_sanitize_gather(const float *source, size_t stride, float *destination,
                        size_t frames) noexcept;
void ae_sanitize_scatter(const float *source, float *destination, size_t stride,
                         size_t frames) noexcept;
}
#endif

namespace ae::detail {
inline void sanitize_gather_portable(const float *source, size_t stride, float *destination,
                                     size_t frames) noexcept {
  for (size_t frame = 0; frame < frames; ++frame) {
    const float value = source[frame * stride];
    destination[frame] = std::isfinite(value) ? value : 0.0f;
  }
}

inline void sanitize_scatter_portable(const float *source, float *destination, size_t stride,
                                      size_t frames) noexcept {
  for (size_t frame = 0; frame < frames; ++frame) {
    destination[frame * stride] = std::isfinite(source[frame]) ? source[frame] : 0.0f;
  }
}

// Copies every stride-th source sample into consecutive destination samples, replacing non-finite
// values with zero. The buffers must not overlap.
inline void sanitize_gather(const float *source, size_t stride, float *destination,
                            size_t frames) noexcept {
#ifdef AUDIO_ENGINE_SANITIZE_ASSEMBLY
  ae_sanitize_gather(source, stride, destination, frames);
#else
  sanitize_gather_portable(source, stride, destination, frames);
#endif
}

// Copies consecutive source samples into every stride-th destination sample, replacing non-finite
// values with zero. The buffers must not overlap.
inline void sanitize_scatter(const float *source, float *destination, size_t stride,
                             size_t frames) noexcept {
#ifdef AUDIO_ENGINE_SANITIZE_ASSEMBLY
  ae_sanitize_scatter(source, destination, stride, frames);
#else
  sanitize_scatter_portable(source, destination, stride, frames);
#endif
}

#ifdef AUDIO_ENGINE_SANITIZE_NEON
inline float32x4_t finite_or_zero(float32x4_t value) noexcept {
  const uint32x4_t finite = vcagtq_f32(vdupq_n_f32(HUGE_VALF), value);
  return vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(value), finite));
}

inline float32x4x4_t transpose(float32x4x4_t rows) noexcept {
  const float32x4x2_t even = vzipq_f32(rows.val[0], rows.val[2]);
  const float32x4x2_t odd = vzipq_f32(rows.val[1], rows.val[3]);
  const float32x4x2_t low = vzipq_f32(even.val[0], odd.val[0]);
  const float32x4x2_t high = vzipq_f32(even.val[1], odd.val[1]);
  return {{low.val[0], low.val[1], high.val[0], high.val[1]}};
}
#endif

// Splits a source of two interleaved channels as sanitize_gather would for each of them.
inline void sanitize_gather_pair(const float *source, float *const destinations[2],
                                 size_t frames) noexcept {
  size_t done = 0;
#ifdef AUDIO_ENGINE_SANITIZE_NEON
  float *const left = destinations[0];
  float *const right = destinations[1];
  for (; frames - done >= 4; done += 4) {
    const float32x4_t low = vld1q_f32(source + done * 2);
    const float32x4_t high = vld1q_f32(source + done * 2 + 4);
    vst1q_f32(left + done, finite_or_zero(vuzp1q_f32(low, high)));
    vst1q_f32(right + done, finite_or_zero(vuzp2q_f32(low, high)));
  }
#endif
  for (size_t channel = 0; channel < 2 && done < frames; ++channel) {
    sanitize_gather(source + done * 2 + channel, 2, destinations[channel] + done, frames - done);
  }
}

// Interleaves two channels as sanitize_scatter would for each of them.
inline void sanitize_scatter_pair(const float *const sources[2], float *destination,
                                  size_t frames) noexcept {
  size_t done = 0;
#ifdef AUDIO_ENGINE_SANITIZE_NEON
  const float *const left = sources[0];
  const float *const right = sources[1];
  for (; frames - done >= 4; done += 4) {
    const float32x4_t first = finite_or_zero(vld1q_f32(left + done));
    const float32x4_t second = finite_or_zero(vld1q_f32(right + done));
    vst1q_f32(destination + done * 2, vzip1q_f32(first, second));
    vst1q_f32(destination + done * 2 + 4, vzip2q_f32(first, second));
  }
#endif
  for (size_t channel = 0; channel < 2 && done < frames; ++channel) {
    sanitize_scatter(sources[channel] + done, destination + done * 2 + channel, 2, frames - done);
  }
}

// Splits four adjacent channels of a source with stride channels as sanitize_gather would for each
// of them.
inline void sanitize_gather_quad(const float *source, size_t stride, float *const destinations[4],
                                 size_t frames) noexcept {
  size_t done = 0;
#ifdef AUDIO_ENGINE_SANITIZE_NEON
  float *const first = destinations[0];
  float *const second = destinations[1];
  float *const third = destinations[2];
  float *const fourth = destinations[3];
  for (; frames - done >= 4; done += 4) {
    const float *row = source + done * stride;
    const float32x4x4_t channels =
        transpose({{finite_or_zero(vld1q_f32(row)), finite_or_zero(vld1q_f32(row + stride)),
                    finite_or_zero(vld1q_f32(row + stride * 2)),
                    finite_or_zero(vld1q_f32(row + stride * 3))}});
    vst1q_f32(first + done, channels.val[0]);
    vst1q_f32(second + done, channels.val[1]);
    vst1q_f32(third + done, channels.val[2]);
    vst1q_f32(fourth + done, channels.val[3]);
  }
#endif
  for (size_t channel = 0; channel < 4 && done < frames; ++channel) {
    sanitize_gather(source + done * stride + channel, stride, destinations[channel] + done,
                    frames - done);
  }
}

// Interleaves four channels into adjacent channels of a destination with stride channels as
// sanitize_scatter would for each of them.
inline void sanitize_scatter_quad(const float *const sources[4], float *destination, size_t stride,
                                  size_t frames) noexcept {
  size_t done = 0;
#ifdef AUDIO_ENGINE_SANITIZE_NEON
  const float *const first = sources[0];
  const float *const second = sources[1];
  const float *const third = sources[2];
  const float *const fourth = sources[3];
  for (; frames - done >= 4; done += 4) {
    float *row = destination + done * stride;
    const float32x4x4_t rows = transpose(
        {{finite_or_zero(vld1q_f32(first + done)), finite_or_zero(vld1q_f32(second + done)),
          finite_or_zero(vld1q_f32(third + done)), finite_or_zero(vld1q_f32(fourth + done))}});
    vst1q_f32(row, rows.val[0]);
    vst1q_f32(row + stride, rows.val[1]);
    vst1q_f32(row + stride * 2, rows.val[2]);
    vst1q_f32(row + stride * 3, rows.val[3]);
  }
#endif
  for (size_t channel = 0; channel < 4 && done < frames; ++channel) {
    sanitize_scatter(sources[channel] + done, destination + done * stride + channel, stride,
                     frames - done);
  }
}
}

#endif
