// AVX2 kernels. They are compiled with a function attribute, so the rest of the
// library still runs on CPUs without AVX2.
#include <immintrin.h>

#include <bit>

#include "pga/backends/simd.hpp"

namespace pga::simd {

bool has_avx2() {
  static const bool available = __builtin_cpu_supports("avx2");
  return available;
}

__attribute__((target("avx2"))) double gather_sum_avx2(const double* values, const vertex_t* ids,
                                                       std::size_t count) {
  double total = 0;
  std::size_t i = 0;
  if (count >= 8) {
    // Two accumulators hide the latency of the additions.
    __m256d a = _mm256_setzero_pd();
    __m256d b = _mm256_setzero_pd();
    const __m256d all = _mm256_castsi256_pd(_mm256_set1_epi64x(-1));
    for (; i + 8 <= count; i += 8) {
      const __m128i first = _mm_loadu_si128(reinterpret_cast<const __m128i*>(ids + i));
      const __m128i second = _mm_loadu_si128(reinterpret_cast<const __m128i*>(ids + i + 4));
      // The masked form takes an explicit source, which avoids a false
      // dependency on the previous contents of the destination register.
      a = _mm256_add_pd(a, _mm256_mask_i32gather_pd(_mm256_setzero_pd(), values, first, all, 8));
      b = _mm256_add_pd(b, _mm256_mask_i32gather_pd(_mm256_setzero_pd(), values, second, all, 8));
    }
    a = _mm256_add_pd(a, b);
    const __m128d half = _mm_add_pd(_mm256_castpd256_pd128(a), _mm256_extractf128_pd(a, 1));
    total = _mm_cvtsd_f64(_mm_add_sd(half, _mm_unpackhi_pd(half, half)));
  }
  for (; i < count; ++i) total += values[ids[i]];
  return total;
}

__attribute__((target("avx2"))) void append_set_bits_avx2(const std::uint64_t* words,
                                                          std::size_t first, std::size_t last,
                                                          std::vector<vertex_t>& out) {
  const auto append = [&](std::size_t i) {
    for (std::uint64_t word = words[i]; word != 0; word &= word - 1) {
      out.push_back(static_cast<vertex_t>(i * 64 + std::countr_zero(word)));
    }
  };
  std::size_t i = first;
  for (; i + 4 <= last; i += 4) {
    const __m256i block = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(words + i));
    if (_mm256_testz_si256(block, block)) continue;
    for (std::size_t j = i; j < i + 4; ++j) append(j);
  }
  for (; i < last; ++i) append(i);
}

}  // namespace pga::simd
