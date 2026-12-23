# Seeed XIAO ESP32-S3 Plus 1.14 IPS Display

適用 Seeed Display Gadgets 1.14 吋 ESP32-S3 Plus。依專案預設使用 16 MB Flash、v2/16m.csv 分割表與 Octal PSRAM。請先確認實機容量並備份原廠韌體。此板型未經實機驗證。

## 建置

在專案根目錄使用已啟動 ESP-IDF 6.1 的終端機。下列建置會重新產生專案設定，不會寫入裝置。

```sh
python3 scripts/build.py seeed/xiao-esp32s3-plus-114 --name xiao-esp32s3-plus-114 --language zh-TW
```

VS Code 的 Target 選 esp32s3，Target Board 選 Seeed XIAO ESP32-S3 Plus 1.14 IPS Display。主控台必須選 USB Serial/JTAG，GPIO43、44 用作按鍵。請勿套用其他板型的 OTA 映像。

## 腳位與驗收

| 功能 | ESP32-S3 GPIO | 實機檢查 |
| --- | --- | --- |
| ST7789 | CS 3、DC 4、CLK 7、MOSI 9、RST 13、BL 12 | 橫向 240×135，確認方向、色彩和邊界。偏移先用 40、53 |
| PDM | CLK 1、DATA 2 | 配網後說「你好小智」，確認收音和喚醒 |
| 外接 MAX98357A | DIN 38、BCLK 39、LRC 40 | 共地，搭配喇叭測試回音，先用低音量 |
| USR1 | 43 | 短按切換對話，長按進入配網 |
| USR2、USR3 | 44、11 | 音量減、加，每次 5 |
| 電池 | 10，ADC1 CH9 | 316k/160k 分壓，充放電依軟體估計，USB 單獨供電時電量無參考價值 |
| Grove | SDA 5、SCL 6 | 保留，未初始化感測器 |

參考 [Seeed 範例](https://github.com/Seeed-Projects/Display-Gadgets/tree/main/code_GFX2/Function/114_ESP32) 與 [Arduino 腳位](https://github.com/espressif/arduino-esp32/tree/master/variants/XIAO_ESP32S3_Plus)。
