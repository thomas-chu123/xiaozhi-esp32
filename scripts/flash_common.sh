#!/usr/bin/env bash
# Shared implementation for {xiao,arduino}_{backup,burn,check}_flash.sh.
set -euo pipefail
umask 077
root=$(cd "$(dirname "$0")/.." && pwd)
board=${1:-}
action=${2:-}
shift 2 || exit 2

die() { echo "$*" >&2; exit 1; }
usage() {
    echo "Usage: scripts/${board}_${action}_flash.sh PORT $args"
}
case "$board:$action" in
    *:backup) args='[output.bin]' ;;
    xiao:burn) args='build | full.bin' ;;
    xiao:check) args='[build | full.bin]' ;;
    arduino:burn) args='sketch | firmware.hex | full.bin' ;;
    arduino:check) args='[sketch | firmware.hex | full.bin]' ;;
    *) exit 2 ;;
esac
case "${1:-}" in -h|--help) usage; exit 0 ;; esac
[[ $# -ge 1 && $# -le 2 && $1 == /dev/* && -c $1 ]] || { usage >&2; exit 2; }
port=$1
file=${2:-}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

if [[ $board == xiao ]]; then
    size=16777216
    esp=(python3 -m esptool)
    if ! python3 -c 'import esptool' 2>/dev/null; then
        # ESP-IDF Installation Manager on macOS
        for py in "$HOME"/.espressif/tools/python/v6.*/venv/bin/python3; do
            if [[ -x $py ]]; then esp=("$py" -m esptool); fi
        done
    fi
    esp+=(--chip esp32s3 --port "$port" --baud 460800)
elif [[ $board == arduino ]]; then
    size=32768
    avr=(avrdude)
    if ! command -v avrdude >/dev/null; then
        for dir in "$HOME"/Library/Arduino15/packages/arduino/tools/avrdude/*; do
            if [[ -x $dir/bin/avrdude ]]; then
                avr=("$dir/bin/avrdude" -C "$dir/etc/avrdude.conf")
            fi
        done
    fi
    avr+=(-p m328p -c arduino -P "$port" -b 115200 -D)
else
    exit 2
fi

check_size() {
    [[ -f $1 && $(wc -c < "$1") -eq $size ]] || die "Expected $size bytes: $1"
}
digest() {
    if command -v shasum >/dev/null; then shasum -a 256 < "$1"; else sha256sum < "$1"; fi
}
confirm() {
    echo "Write $file to $board on $port? Type $board to confirm:" >&2
    read -r reply && [[ $reply == "$board" ]] || die "Cancelled"
}

if [[ $action == backup ]]; then
    if [[ -z $file ]]; then
        mkdir -p "$root/backups"
        file="$root/backups/$board-$(date +%Y%m%d-%H%M%S).bin"
    fi
    [[ $file == *.bin && ! -e $file && ! -e $file.sha256 ]] || die "Choose a new .bin path"
    if [[ $board == xiao ]]; then
        "${esp[@]}" read-flash 0 ALL "$tmp/full.bin"
    else
        "${avr[@]}" -n -A -U "flash:r:$tmp/full.bin:r"
    fi
    check_size "$tmp/full.bin"
    hash=$(digest "$tmp/full.bin")
    set -C
    cat "$tmp/full.bin" > "$file"
    printf '%s  %s\n' "${hash%% *}" "$file" > "$file.sha256"
    echo "Saved $file and $file.sha256"
    exit 0
fi

if [[ -z $file ]]; then
    [[ $action == check ]] || { usage >&2; exit 2; }
    if [[ $board == xiao ]]; then
        "${esp[@]}" flash-id
    else
        "${avr[@]}" -n -v
    fi
    exit 0
fi

if [[ $file == *.bin ]]; then
    check_size "$file"
    if [[ -f $file.sha256 ]]; then
        hash=$(digest "$file")
        [[ ${hash%% *} == "$(awk 'NR==1 {print $1}' "$file.sha256")" ]] || die "SHA-256 mismatch"
    fi
fi

if [[ $board == xiao ]]; then
    case "$file" in
        build)
            cd "$root/build"
            grep -q '"BOARD_TYPE_SEEED_XIAO_ESP32S3_PLUS_114": true' config/sdkconfig.json ||
                die "Build is not for XIAO ESP32-S3 Plus 1.14"
            images=(@flash_args)
            if [[ $action == burn ]]; then
                "${esp[0]}" "$root/scripts/xiao_versions.py" "$port"
            fi
            ;;
        *.bin) images=(0x0 "$file") ;;
        *) die "Expected build or a full 16 MiB .bin" ;;
    esac
    if [[ $action == burn ]]; then
        confirm
        "${esp[@]}" write-flash "${images[@]}"
    else
        "${esp[@]}" verify-flash "${images[@]}"
    fi
else
    case "$file" in
        sketch)
            cli=arduino-cli
            if ! command -v arduino-cli >/dev/null; then
                cli='/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli'
            fi
            "$cli" compile --fqbn arduino:avr:uno --output-dir "$tmp" \
                "$root/main/boards/seeed/xiao-esp32s3-plus-114/seeeduino_slave"
            image="$tmp/seeeduino_slave.ino.hex:i"
            ;;
        *.with_bootloader.hex) die "Use the sketch-only .hex" ;;
        *.hex)
            [[ -s $file ]] || die "Missing or empty HEX file"
            cp "$file" "$tmp/sketch.hex"
            image="$tmp/sketch.hex:i"
            ;;
        *.bin)
            # Uno Optiboot occupies the last 512 bytes. Restore only application pages.
            dd if="$file" of="$tmp/app.bin" bs=512 count=63 2>/dev/null
            [[ $(wc -c < "$tmp/app.bin") -eq 32256 ]] || die "Incomplete application"
            image="$tmp/app.bin:r"
            ;;
        *) die "Expected sketch, .hex or a full 32 KiB .bin" ;;
    esac
    if [[ $action == burn ]]; then
        confirm
        "${avr[@]}" -U "flash:w:$image"
    else
        "${avr[@]}" -n -U "flash:v:$image"
    fi
fi
