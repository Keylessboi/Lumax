/**
 * @file src/frame_trace.h
 * @brief Optional per-frame pipeline tracing in Chrome trace-event JSON (open in ui.perfetto.dev).
 *
 * Enabled only when the LUMAX_TRACE environment variable names an output file. Frames are
 * pipelined, so consecutive frames are spread over four rows to keep each one a clean flame.
 */
#pragma once

// standard includes
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace frametrace {
  using time_point = std::chrono::steady_clock::time_point;  ///< Clock used by every span.

  inline constexpr int input_row = 1;  ///< Row for input packet handling.

  /// Row a frame is drawn on.
  inline int frame_row(long long frame) {
    return 10 + static_cast<int>(frame % 4);
  }

  /// Stamps gathered on the capture and encode threads, joined again on the send thread.
  struct stages_t {
    long long frame {-1};  ///< Frame index owning this slot.
    time_point arrival;  ///< Capture callback delivered the frame.
    time_point taken;  ///< Encoder took the frame from the queue.
    time_point converted;  ///< Conversion finished, encode submitted.
    time_point encoded;  ///< Encoded packet available.
  };

  /// Trace output file, or nullptr when tracing is off.
  inline std::FILE *file() {
    static std::FILE *out = [] {
      const char *path = std::getenv("LUMAX_TRACE");
      std::FILE *f = path && *path ? std::fopen(path, "w") : nullptr;
      if (f) {
        std::fputs("[\n", f);  // the closing bracket is optional in this format
      }
      return f;
    }();
    return out;
  }

  inline bool enabled() {
    return file() != nullptr;
  }

  inline std::mutex &mutex() {
    static std::mutex m;
    return m;
  }

  inline double us(time_point t) {
    return std::chrono::duration<double, std::micro>(t.time_since_epoch()).count();
  }

  /// Write one complete span.
  inline void span(const char *name, int row, time_point begin, time_point end, long long frame = -1) {
    if (!enabled() || end < begin) {
      return;
    }
    std::lock_guard lock {mutex()};
    std::fprintf(file(), "{\"name\":\"%s\",\"ph\":\"X\",\"pid\":1,\"tid\":%d,\"ts\":%.1f,\"dur\":%.1f,\"args\":{\"frame\":%lld}},\n", name, row, us(begin), us(end) - us(begin), frame);
  }

  /// Flush buffered events so the file can be copied while the host runs.
  inline void flush() {
    if (enabled()) {
      std::lock_guard lock {mutex()};
      std::fflush(file());
    }
  }

  inline std::array<stages_t, 256> &slots() {
    static std::array<stages_t, 256> s;
    return s;
  }

  /// Record the capture and convert stamps of a frame about to be encoded.
  inline void begin_frame(long long frame, time_point arrival, time_point taken, time_point converted) {
    if (!enabled()) {
      return;
    }
    std::lock_guard lock {mutex()};
    slots()[frame % 256] = {frame, arrival, taken, converted, {}};
  }

  /// Record the moment the encoder delivered a frame.
  inline void mark_encoded(long long frame) {
    if (!enabled()) {
      return;
    }
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock {mutex()};
    if (auto &slot = slots()[frame % 256]; slot.frame == frame) {
      slot.encoded = now;
    }
  }

  /// Fetch the stamps of a frame; `frame` is -1 in the result when none were recorded.
  inline stages_t stages(long long frame) {
    std::lock_guard lock {mutex()};
    const auto &slot = slots()[frame % 256];
    return slot.frame == frame ? slot : stages_t {};
  }

  /// Emit the whole capture-to-socket flame of one frame.
  inline void frame_sent(long long frame, time_point captured, time_point fanout, time_point sent) {
    if (!enabled()) {
      return;
    }
    const int row = frame_row(frame);
    span("frame", row, captured, sent, frame);
    if (const auto s = stages(frame); s.frame == frame) {
      span("compositor -> Lumax", row, captured, s.arrival, frame);
      span("wait for encoder", row, s.arrival, s.taken, frame);
      span("convert", row, s.taken, s.converted, frame);
      span("VideoToolbox encode", row, s.converted, s.encoded, frame);
      span("wait for sender", row, s.encoded, fanout, frame);
    }
    span("packetize + send", row, fanout, sent, frame);
    if (frame % 60 == 0) {
      flush();
    }
  }
}  // namespace frametrace
