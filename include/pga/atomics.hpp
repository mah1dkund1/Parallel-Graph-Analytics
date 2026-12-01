// Atomic helpers used by vertex programs. They work on plain arrays, so serial
// code, OpenMP threads and MPI ranks can share the same program.
#pragma once

#include <atomic>

namespace pga {

template <class T>
T atomic_load(const T& location) {
  // atomic_ref<const T> only arrives in C++26; a load never writes.
  return std::atomic_ref<T>(const_cast<T&>(location)).load(std::memory_order_relaxed);
}

// Lowers location to value if value is smaller. Returns the previous value, so
// "value < atomic_min(x, value)" means this call made the improvement.
template <class T>
T atomic_min(T& location, T value) {
  std::atomic_ref<T> ref(location);
  T old = ref.load(std::memory_order_relaxed);
  while (value < old && !ref.compare_exchange_weak(old, value, std::memory_order_relaxed)) {
  }
  return old;
}

}  // namespace pga
