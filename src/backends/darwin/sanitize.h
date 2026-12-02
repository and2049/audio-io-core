#ifndef AUDIO_ENGINE_DARWIN_SANITIZE_H
#define AUDIO_ENGINE_DARWIN_SANITIZE_H

#include <cmath>
#include <cstddef>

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
}

#endif
