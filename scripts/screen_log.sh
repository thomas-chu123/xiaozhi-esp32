#minicom -D /dev/cu.usbmodem212101 -b 115200 -C esp32.log
osascript <<'EOF'
tell application "iTerm"
    create window with default profile
    tell current session of current window
        write text "screen -L -Logfile esp32.log /dev/cu.usbmodem212101 115200"
    end tell
    activate
end tell
EOF
