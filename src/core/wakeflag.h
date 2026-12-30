#pragma once
#include <atomic>

// Set by the settings page's /wake (network task), taken by the screen loop, which then acts as if touched.
inline std::atomic<bool> wakeRequested{false};
