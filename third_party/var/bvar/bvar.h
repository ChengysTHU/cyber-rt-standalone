/******************************************************************************
 * CyberRT standalone build - no-op bvar shim
 *
 * Provides the minimal bvar API surface used by CyberRT's statistics module
 * so the core logic can be built without linking Baidu's brpc/bvar.
 * Replace this header with the real bvar (brpc) when metrics are required.
 *****************************************************************************/

#ifndef THIRD_PARTY_VAR_BVAR_BVAR_H_
#define THIRD_PARTY_VAR_BVAR_BVAR_H_

#include <cstdint>
#include <string>
#include <type_traits>

namespace bvar {

// Adder: accumulates samples pushed via operator<<.
template <typename T>
class Adder {
 public:
  explicit Adder(const std::string& /*name*/) : value_(0) {}

  Adder& operator<<(T v) {
    value_ += v;
    return *this;
  }

  T get_value() const { return value_; }
  void set_value(T v) { value_ = v; }

 private:
  T value_{0};
};

// Status: single value that can be read/written.
template <typename T>
class Status {
 public:
  Status(const std::string& /*name*/, T v = T()) : value_(v) {}

  void set_value(T v) { value_ = v; }
  T get_value() const { return value_; }

 private:
  T value_{0};
};

// LatencyRecorder: accumulates latency samples (microseconds in CyberRT).
class LatencyRecorder {
 public:
  LatencyRecorder(const std::string& /*name*/,
                  const std::string& /*tag*/ = "",
                  int /*window*/ = 1)
      : latency_(0), count_(0) {}

  template <typename T, typename std::enable_if<
                            std::is_arithmetic<T>::value, int>::type = 0>
  LatencyRecorder& operator<<(T v) {
    latency_ += static_cast<uint64_t>(v);
    ++count_;
    return *this;
  }

  uint64_t latency() const { return latency_; }
  uint64_t count() const { return count_; }

 private:
  uint64_t latency_{0};
  uint64_t count_{0};
};

}  // namespace bvar

#endif  // THIRD_PARTY_VAR_BVAR_BVAR_H_
