#include "sample_conversion.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>

namespace ae {
namespace {
// A sample layout as compile-time constants, so that a conversion loop instantiated with it is
// compiled for that one layout.
template <uint32_t Bytes, bool Floating, bool BigEndian> struct FixedFormat {
  static constexpr uint32_t bytes = Bytes;
  static constexpr bool floating = Floating;
  static constexpr bool big_endian = BigEndian;
};

template <uint32_t Bytes, bool Floating, typename Convert>
void convert_fixed(bool big_endian, Convert convert) noexcept {
  if (big_endian) {
    convert(FixedFormat<Bytes, Floating, true>{});
  } else {
    convert(FixedFormat<Bytes, Floating, false>{});
  }
}

template <typename Convert> void convert_as(SampleFormat format, Convert convert) noexcept {
  if (format.floating) {
    switch (format.bytes) {
    case 4:
      return convert_fixed<4, true>(format.big_endian, convert);
    case 8:
      return convert_fixed<8, true>(format.big_endian, convert);
    default:
      return;
    }
  }
  switch (format.bytes) {
  case 2:
    return convert_fixed<2, false>(format.big_endian, convert);
  case 3:
    return convert_fixed<3, false>(format.big_endian, convert);
  case 4:
    return convert_fixed<4, false>(format.big_endian, convert);
  default:
    return;
  }
}

template <typename Format> uint64_t read_sample(const uint8_t *source) noexcept {
  uint64_t value = 0;
  for (uint32_t i = 0; i < Format::bytes; ++i) {
    const uint32_t byte = Format::big_endian ? Format::bytes - 1 - i : i;
    value |= static_cast<uint64_t>(source[byte]) << (i * 8);
  }
  return value;
}

template <typename Format> void write_sample(uint8_t *destination, uint64_t value) noexcept {
  for (uint32_t i = 0; i < Format::bytes; ++i) {
    const uint32_t byte = Format::big_endian ? Format::bytes - 1 - i : i;
    destination[byte] = static_cast<uint8_t>(value >> (i * 8));
  }
}

template <typename Format>
void decode(const void *source, float *destination, uint32_t frames) noexcept {
  const auto *bytes = static_cast<const uint8_t *>(source);
  for (uint32_t i = 0; i < frames; ++i) {
    const uint64_t raw = read_sample<Format>(bytes + static_cast<size_t>(i) * Format::bytes);
    float value;
    if constexpr (Format::floating) {
      if constexpr (Format::bytes == 4) {
        value = std::bit_cast<float>(static_cast<uint32_t>(raw));
      } else {
        const double sample = std::bit_cast<double>(raw);
        value = std::isfinite(sample) && std::abs(sample) <= std::numeric_limits<float>::max()
                    ? static_cast<float>(sample)
                    : 0.0f;
      }
    } else {
      const uint64_t sign = uint64_t{1} << (Format::bytes * 8 - 1);
      const int64_t signed_value = (raw & sign) != 0
                                       ? static_cast<int64_t>(raw) - static_cast<int64_t>(sign * 2)
                                       : static_cast<int64_t>(raw);
      value = static_cast<float>(static_cast<double>(signed_value) / static_cast<double>(sign));
    }
    destination[i] = std::isfinite(value) ? value : 0.0f;
  }
}

template <typename Format>
void encode(const float *source, void *destination, uint32_t frames) noexcept {
  auto *bytes = static_cast<uint8_t *>(destination);
  for (uint32_t i = 0; i < frames; ++i) {
    const float value = std::isfinite(source[i]) ? source[i] : 0.0f;
    uint64_t raw;
    if constexpr (Format::floating) {
      raw = Format::bytes == 4 ? std::bit_cast<uint32_t>(value)
                               : std::bit_cast<uint64_t>(static_cast<double>(value));
    } else {
      const double scale = static_cast<double>(uint64_t{1} << (Format::bytes * 8 - 1));
      const double sample =
          std::clamp(std::round(static_cast<double>(value) * scale), -scale, scale - 1.0);
      raw = static_cast<uint64_t>(static_cast<int64_t>(sample));
    }
    write_sample<Format>(bytes + static_cast<size_t>(i) * Format::bytes, raw);
  }
}
}

bool valid_format(SampleFormat format) noexcept {
  return format.floating ? format.bytes == 4 || format.bytes == 8
                         : format.bytes >= 2 && format.bytes <= 4;
}

void decode_samples(SampleFormat format, const void *source, float *destination,
                    uint32_t frames) noexcept {
  convert_as(format, [&]<typename Format>(Format) { decode<Format>(source, destination, frames); });
}

void encode_samples(SampleFormat format, const float *source, void *destination,
                    uint32_t frames) noexcept {
  convert_as(format, [&]<typename Format>(Format) { encode<Format>(source, destination, frames); });
}
}
