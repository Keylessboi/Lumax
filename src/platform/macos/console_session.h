/**
 * @file src/platform/macos/console_session.h
 * @brief Whether this login session owns the physical console (C and C++ safe).
 *
 * A fast-user-switched session keeps running its own WindowServer state but is not on the console.
 * There, virtual displays cannot be activated and input must not enter at the HID level.
 */
#pragma once

#include <ApplicationServices/ApplicationServices.h>
#include <stdbool.h>
#include <time.h>

/// True when this session is the one on the physical console; cached for one second.
static inline bool lumax_session_on_console(void) {
  static uint64_t checked = 0;
  static bool on_console = true;
  const uint64_t now = clock_gettime_nsec_np(CLOCK_MONOTONIC);
  if (checked == 0 || now - checked > 1000000000ULL) {
    CFDictionaryRef session = CGSessionCopyCurrentDictionary();
    if (session) {
      CFTypeRef value = CFDictionaryGetValue(session, CFSTR("kCGSSessionOnConsoleKey"));
      on_console = !value || CFBooleanGetValue((CFBooleanRef) value);
      CFRelease(session);
    }
    checked = now;
  }
  return on_console;
}

/// Where to post synthetic input: hardware level on the console, session level in the background.
static inline CGEventTapLocation lumax_event_tap(void) {
  return lumax_session_on_console() ? kCGHIDEventTap : kCGSessionEventTap;
}
