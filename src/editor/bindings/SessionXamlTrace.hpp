#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace aero_studio::detail {

// Opt-in timings for the synchronous work done while opening a XAML tab.
class XamlOpenTrace {
public:
    explicit XamlOpenTrace(const char* section, bool active = true) noexcept
        : section_(section), enabled_(active && Enabled()) {
        if (enabled_) previous_ = Clock::now();
    }

    void Checkpoint(const char* stage) noexcept {
        if (!enabled_) return;
        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double, std::milli>(now - previous_).count();
        previous_ = now;
        std::fprintf(stderr, "[XAML latency] %s.%s %.3f ms\n", section_, stage, elapsed);
    }

private:
    using Clock = std::chrono::steady_clock;
    static bool Enabled() noexcept {
        static const bool enabled = std::getenv("AEROSTUDIO_TRACE_XAML_OPEN") != nullptr;
        return enabled;
    }

    const char* section_;
    bool enabled_;
    Clock::time_point previous_{};
};

} // namespace aero_studio::detail
