#pragma once
#include <driver/gpio.h>

// XIAO ESP32-S3 Plus, Display Gadgets 1.14. Grove shares I2C with the onboard IMU.
namespace xiao114 {
constexpr auto grove_sda = GPIO_NUM_5, grove_scl = GPIO_NUM_6;
constexpr auto mic_clk = GPIO_NUM_1, mic_data = GPIO_NUM_2;
constexpr auto amp_data = GPIO_NUM_38, amp_bclk = GPIO_NUM_39, amp_ws = GPIO_NUM_40;
constexpr auto usr1 = GPIO_NUM_43, usr2 = GPIO_NUM_44, usr3 = GPIO_NUM_11;
constexpr auto cs = GPIO_NUM_3, dc = GPIO_NUM_4, clk = GPIO_NUM_7, mosi = GPIO_NUM_9;
constexpr auto rst = GPIO_NUM_13, bl = GPIO_NUM_12;
constexpr int width = 240, height = 135, offset_x = 40, offset_y = 53;
}  // namespace xiao114
