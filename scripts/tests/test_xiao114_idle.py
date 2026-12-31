import subprocess
import tempfile
import unittest
from pathlib import Path


BOARD = Path(__file__).resolve().parents[2] / "main/boards/seeed/xiao-esp32s3-plus-114"


class XiaoIdleTest(unittest.TestCase):
    def test_firmware_idle_policy(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / "idle"
            subprocess.run(
                ["c++", "-std=c++17", "-I", str(BOARD), "-x", "c++", "-", "-o", str(binary)],
                input=r"""
#include <cassert>
#include <initializer_list>
#include "idle_policy.h"
using namespace xiao114;

int main() {
    IdlePolicy policy;
    constexpr auto s = IdlePolicy::second;
    constexpr int64_t start = 9000 * s;
    assert(policy.Update(start, true) == Stage::Active);
    assert(policy.Update(start + 30*s - 1, true) == Stage::Active);
    assert(policy.Update(start + 30*s, true) == Stage::Dim);
    assert(policy.Update(start + 60*s - 1, true) == Stage::Dim);
    assert(policy.Update(start + 60*s, true) == Stage::Dark);
    assert(policy.Update(start + 1800*s - 1, true) == Stage::Dark);
    assert(policy.Update(start + 1800*s, true) == Stage::Light);
    assert(policy.Remaining(start + 1800*s) == 27000*s);
    assert(policy.Remaining(start + 1801*s) == 26999*s);
    assert(policy.Remaining(start + 7200*s) == 21600*s);
    assert(policy.Remaining(start + 28800*s - 1) == 1);
    assert(policy.Remaining(start + 28800*s) == 0);

    for (int elapsed : {31, 61, 1800}) {
        policy = {};
        policy.Update(start, true);
        auto now = start + elapsed*s;
        policy.Update(now, true);
        assert(policy.Update(now + s, false) == Stage::Active);
        assert(policy.Update(now + 5000*s, true) == Stage::Active);
        assert(policy.Update(now + 5030*s, true) == Stage::Dim);
    }
    assert(IdlePolicy::EnterDeep(true, false, true));
    assert(!IdlePolicy::EnterDeep(true, true, true));
    assert(!IdlePolicy::EnterDeep(false, false, true));
    assert(!IdlePolicy::EnterDeep(true, false, false));
}
""",
                text=True,
                check=True,
            )
            subprocess.run([str(binary)], check=True)
