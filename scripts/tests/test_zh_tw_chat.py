import subprocess
import tempfile
import unittest
from pathlib import Path


class TraditionalChatTest(unittest.TestCase):
    def test_chat_text(self):
        cases = [
            ("", ""),
            ("今天天气怎么样？", "今天天氣怎麼樣？"),
            ("台湾这里有台风。", "臺灣這裡有颱風。"),
            ("皇后后来剪了头发。", "皇后後來剪了頭髮。"),
            ("Hey, Kira 🐈 设个5分钟闹钟", "Hey, Kira 🐈 設個5分鐘鬧鐘"),
            ("繁體中文與简体中文", "繁體中文與簡體中文"),
            ("ESP32-S3 25°C 🌦", "ESP32-S3 25°C 🌦"),
        ]
        source = r"""
#include "zh_tw/chat_text.h"
#include <iostream>
int main() {
    std::string line;
    while (std::getline(std::cin, line)) {
        zh_tw::ConvertChatText(line);
        std::cout << line << '\n';
    }
}
"""
        with tempfile.TemporaryDirectory() as directory:
            binary = Path(directory) / "chat"
            include = Path(__file__).resolve().parents[2] / "main"
            subprocess.run(["c++", "-std=c++17", "-I", include, "-x", "c++", "-",
                            "-o", binary], input=source, text=True, check=True)
            result = subprocess.run([binary], input="".join(s + "\n" for s, _ in cases),
                                    capture_output=True, text=True, check=True)
            self.assertEqual(result.stdout.splitlines(), [t for _, t in cases])
