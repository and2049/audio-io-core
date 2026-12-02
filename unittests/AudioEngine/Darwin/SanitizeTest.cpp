#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <sys/mman.h>
#include <unistd.h>

#include "Check.h"
#include "backends/darwin/sanitize.h"

namespace {
constexpr uint32_t kSentinel = 0x7fc0beefu;

// Places a float array so that it ends exactly where an inaccessible page begins and is preceded
// by a sentinel, so that an access past either end is detected.
class Guarded {
public:
  explicit Guarded(size_t count) : count_(count) {
    const size_t page = static_cast<size_t>(getpagesize());
    const size_t bytes = (count + 1) * sizeof(float);
    span_ = (bytes + page - 1) / page * page;
    base_ = mmap(nullptr, span_ + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    AE_CHECK(base_ != MAP_FAILED);
    AE_CHECK(mprotect(static_cast<char *>(base_) + span_, page, PROT_NONE) == 0);
    data_ = reinterpret_cast<float *>(static_cast<char *>(base_) + span_ - count * sizeof(float));
    set(-1, kSentinel);
  }
  Guarded(const Guarded &) = delete;
  Guarded &operator=(const Guarded &) = delete;
  ~Guarded() { munmap(base_, span_ + static_cast<size_t>(getpagesize())); }

  float *data() { return data_; }
  size_t size() const { return count_; }
  uint32_t get(ptrdiff_t index) const {
    uint32_t bits;
    std::memcpy(&bits, data_ + index, sizeof(bits));
    return bits;
  }
  void set(ptrdiff_t index, uint32_t bits) { std::memcpy(data_ + index, &bits, sizeof(bits)); }
  void fill(uint32_t bits) {
    for (size_t i = 0; i < count_; ++i) {
      set(static_cast<ptrdiff_t>(i), bits);
    }
  }

private:
  size_t count_;
  size_t span_ = 0;
  void *base_ = nullptr;
  float *data_ = nullptr;
};

constexpr uint32_t kPatterns[] = {
    0x00000000u, 0x80000000u, 0x00000001u, 0x807fffffu, 0x00800000u, 0x3f800000u, 0xbf800000u,
    0x7f7fffffu, 0xff7fffffu, 0x7f800000u, 0xff800000u, 0x7f800001u, 0xff800001u, 0x7fc00000u,
    0xffc00000u, 0x7fffffffu, 0xffffffffu, 0x3e99999au, 0xc2f6e979u,
};

uint32_t pattern(size_t index, size_t seed) {
  return kPatterns[(index * 7 + seed) % (sizeof(kPatterns) / sizeof(kPatterns[0]))];
}

uint32_t expected(uint32_t bits) { return (bits & 0x7f800000u) == 0x7f800000u ? 0u : bits; }

using Gather = void (*)(const float *, size_t, float *, size_t) noexcept;
using Scatter = void (*)(const float *, float *, size_t, size_t) noexcept;

void check_gather(Gather gather, size_t stride, size_t frames, size_t seed) {
  Guarded source(frames == 0 ? 0 : (frames - 1) * stride + 1);
  Guarded destination(frames);
  for (size_t i = 0; i < source.size(); ++i) {
    source.set(static_cast<ptrdiff_t>(i), pattern(i, seed));
  }
  destination.fill(kSentinel);
  gather(source.data(), stride, destination.data(), frames);
  for (size_t frame = 0; frame < frames; ++frame) {
    AE_CHECK(destination.get(static_cast<ptrdiff_t>(frame)) ==
             expected(pattern(frame * stride, seed)));
  }
  AE_CHECK(destination.get(-1) == kSentinel);
}

void check_scatter(Scatter scatter, size_t stride, size_t frames, size_t seed) {
  Guarded source(frames);
  Guarded destination(frames == 0 ? 0 : (frames - 1) * stride + 1);
  for (size_t i = 0; i < frames; ++i) {
    source.set(static_cast<ptrdiff_t>(i), pattern(i, seed));
  }
  destination.fill(kSentinel);
  scatter(source.data(), destination.data(), stride, frames);
  for (size_t i = 0; i < destination.size(); ++i) {
    const uint32_t bits = destination.get(static_cast<ptrdiff_t>(i));
    AE_CHECK(bits == (i % stride == 0 ? expected(pattern(i / stride, seed)) : kSentinel));
  }
  AE_CHECK(destination.get(-1) == kSentinel);
}

void check_all(Gather gather, Scatter scatter) {
  for (size_t stride = 1; stride <= 9; ++stride) {
    for (size_t frames = 0; frames <= 70; ++frames) {
      for (size_t seed = 0; seed < 19; ++seed) {
        check_gather(gather, stride, frames, seed);
        check_scatter(scatter, stride, frames, seed);
      }
    }
  }
  for (size_t stride : {size_t{1}, size_t{2}, size_t{64}}) {
    check_gather(gather, stride, 4099, 3);
    check_scatter(scatter, stride, 4099, 5);
  }
}
}

int main() {
  AE_CHECK(expected(std::bit_cast<uint32_t>(std::numeric_limits<float>::infinity())) == 0);
  AE_CHECK(expected(std::bit_cast<uint32_t>(std::numeric_limits<float>::max())) != 0);
  check_all(ae::detail::sanitize_gather_portable, ae::detail::sanitize_scatter_portable);
  check_all(ae::detail::sanitize_gather, ae::detail::sanitize_scatter);
#ifdef AUDIO_ENGINE_SANITIZE_ASSEMBLY
  check_all(ae_sanitize_gather, ae_sanitize_scatter);
#endif
  return 0;
}
