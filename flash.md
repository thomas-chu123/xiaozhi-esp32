# XIAO
./scripts/xiao_backup_flash.sh /dev/cu.usbmodem21201
./scripts/xiao_check_flash.sh /dev/cu.usbmodem21201 build
./scripts/xiao_burn_flash.sh /dev/cu.usbmodem21201 build

# Arduino
./scripts/arduino_backup_flash.sh /dev/cu.usbserial-AH00ZNMW
./scripts/arduino_check_flash.sh /dev/cu.usbserial-AH00ZNMW sketch
./scripts/arduino_burn_flash.sh /dev/cu.usbserial-AH00ZNMW sketch
