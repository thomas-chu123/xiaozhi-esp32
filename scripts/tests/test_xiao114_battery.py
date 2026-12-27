import subprocess
import tempfile
import unittest
from pathlib import Path

BOARD = Path(__file__).resolve().parents[2] / "main/boards/seeed/xiao-esp32s3-plus-114"


class XiaoBatteryTest(unittest.TestCase):
    def test_voltage_trend(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "battery"
            subprocess.run(
                ["c++", "-std=c++17", "-I", str(BOARD), "-x", "c++", "-", "-o", str(binary)],
                input=r"""
#include <cassert>
#include "battery_trend.h"
using namespace xiao114;

int main() {
    BatteryTrend slow, step, noise;
    auto dt = BatteryTrend::interval;
    for (int i = 0; i < 72; ++i) {
        slow.Update(i * dt, 3960 + i / 12);
        slow.Update(i * dt + 1, 4200);
        step.Update(i * dt, i < 30 ? 3900 : 4000);
        noise.Update(i * dt, 3960 + (i % 2 ? 3 : -3));
        assert(!noise.rising && !step.rising);
        if (i < 71) assert(!slow.rising);
        if (i == 50) assert(slow.mv > 3960 && slow.mv < 3970);
    }
    assert(slow.rising);
    auto gap = slow;
    gap.Update(90 * dt, 3900);
    assert(!gap.rising && gap.mv == 3900);
    slow.Update(72 * dt, 3900);
    assert(!slow.rising && slow.mv < 3960);
}
""",
                text=True,
                check=True,
            )
            subprocess.run([binary], check=True)
