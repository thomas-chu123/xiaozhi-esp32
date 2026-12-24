#include "grove_scanner.h"

#include <driver/i2c_master.h>
#include <esp_log.h>
#include <cstdio>
#include "application.h"
#include "config.h"
#include "mcp_server.h"

namespace xiao114 {
namespace {
constexpr char tag[] = "GroveI2C";
i2c_master_bus_handle_t bus = nullptr;
// Only startup and the application task access the cached result and busy flag.
std::string last_scan;
bool scanning = false;

std::string Scan() {
    std::string addresses;
    bool imu_address = false;
    // Skip reserved 7-bit addresses. Probe only, without reading or writing registers.
    for (int addr = 0x08; addr <= 0x77; ++addr) {
        const auto err = i2c_master_probe(bus, addr, 30);
        if (err == ESP_ERR_NOT_FOUND) {
            continue;
        }
        if (err != ESP_OK) {
            ESP_LOGW(tag, "Probe 0x%02X failed: %s", addr, esp_err_to_name(err));
            return std::string("I2C 掃描中斷，請檢查接線與上拉電阻。") + esp_err_to_name(err);
        }
        char hex[5];
        std::snprintf(hex, sizeof(hex), "0x%02X", addr);
        if (!addresses.empty()) {
            addresses += ", ";
        }
        addresses += hex;
        imu_address |= addr == 0x6A;
    }
    ESP_LOGI(tag, "SDA=%d SCL=%d ACK: %s", grove_sda, grove_scl,
             addresses.empty() ? "none" : addresses.c_str());
    if (addresses.empty()) {
        return "I2C 沒有位址回應，板載 IMU 的 0x6A 也沒有回應。";
    }
    return "I2C 回應位址：" + addresses +
           (imu_address ? "。0x6A 通常是板載 IMU。" : "。板載 IMU 的 0x6A 沒有回應。") +
           "位址無法確認型號、Hub 插座或感測值。";
}

void Refresh(void*) {
    Application::GetInstance().Schedule([result = Scan()]() mutable {
        last_scan = std::move(result);
        scanning = false;
    });
    vTaskDelete(nullptr);
}

ToolResult Query(const PropertyList& properties) {
    if (!bus) {
        return std::unexpected("Grove I2C 初始化失敗，請檢查接線並重新開機。");
    }
    if (scanning) {
        return std::string("掃描中，請稍後用 refresh=false 查詢。");
    }
    if (properties["refresh"].value<bool>()) {
        scanning = true;
        if (xTaskCreate(Refresh, "grove_scan", 4096, nullptr, 2, nullptr) != pdPASS) {
            scanning = false;
            return std::unexpected("記憶體不足，無法啟動 I2C 掃描。");
        }
        return std::string("已啟動掃描，請用 refresh=false 再次查詢結果。");
    }
    return last_scan;
}
}  // namespace

void InitGroveScanner() {
    i2c_master_bus_config_t cfg = {};
    cfg.i2c_port = I2C_NUM_0;
    cfg.sda_io_num = grove_sda;
    cfg.scl_io_num = grove_scl;
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.glitch_ignore_cnt = 7;
    cfg.flags.enable_internal_pullup = true;
    const auto err = i2c_new_master_bus(&cfg, &bus);
    if (err == ESP_OK) {
        last_scan = Scan();
    } else {
        bus = nullptr;
        ESP_LOGW(tag, "Bus init failed: %s", esp_err_to_name(err));
    }
    McpServer::GetInstance().AddTool(
        "self.grove.scan",
        "查詢開機或最近一次 Grove I2C 掃描結果。僅要求重新掃描時設 refresh=true，"
        "然後用 refresh=false 取得結果。不可依位址猜測感測值或型號。",
        PropertyList({Property("refresh", kPropertyTypeBoolean, false)}), Query);
}
}  // namespace xiao114
