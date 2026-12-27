#pragma once
#include <cstdint>

namespace xiao114 {
struct BatteryTrend {
    static constexpr int64_t interval = 5000000;
    int64_t last = -1;
    int mv = 0;
    int sum = 0, count = 0;
    int history[5]{};
    bool rising = false;

    void Update(int64_t now, int sample) {
        if (last >= 0 && now - last < interval)
            return;
        if (last < 0 || now - last > 3 * interval) {
            *this = BatteryTrend{};
            mv = sample;
        }
        last = now;
        // Keep capacity independent of the inferred direction.
        mv = (3 * mv + sample + 2) / 4;
        sum += sample;
        if (history[4] && mv < history[4] - 8)
            rising = false;
        if (++count == 12) {
            int average = (sum + 6) / 12;
            // At 100 mA a 1 Ah cell may gain only 1-2 mV per minute.
            // Require a rise in both halves, ignoring a single step in load.
            rising = history[0] && history[2] > history[0] && average > history[3] &&
                     average - history[0] >= 5 && mv >= average - 8;
            for (int i = 0; i < 4; ++i)
                history[i] = history[i + 1];
            history[4] = average;
            sum = count = 0;
        }
    }
};
}  // namespace xiao114
