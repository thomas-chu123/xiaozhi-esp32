#pragma once
#include <cstdint>

namespace xiao114 {
enum class Stage { Active, Dim, Dark, Light };
struct IdlePolicy {
    static constexpr int64_t second = 1000000;
    static constexpr int64_t deep_after = 8 * 3600 * second;
    int64_t since = -1;

    Stage Update(int64_t now, bool idle) {
        if (!idle || since < 0)
            since = idle ? now : -1;
        if (!idle)
            return Stage::Active;
        auto elapsed = now - since;
        if (elapsed >= 1800 * second)
            return Stage::Light;
        if (elapsed >= 60 * second)
            return Stage::Dark;
        return elapsed >= 30 * second ? Stage::Dim : Stage::Active;
    }

    int64_t Remaining(int64_t now) const { return deep_after - (now - since); }

    static bool EnterDeep(bool timer, bool button, bool idle) { return timer && !button && idle; }
};
}  // namespace xiao114
