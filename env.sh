# ESP-IDF environment activation for the bike computer project.
# Usage:   source env.sh
# Run this once in every new shell (or let VSCode ESP-IDF plugin do it).
export IDF_PATH="$HOME/esp/esp-idf"
export IDF_TOOLS_PATH="$HOME/.espressif"
source "$IDF_PATH/export.sh" >/dev/null

# Default target for the E32R35T board (original ESP32, ESP-WROOM-32E).
alias idf="idf.py"
echo "ESP-IDF activated: $(idf.py --version 2>/dev/null | head -1)"
