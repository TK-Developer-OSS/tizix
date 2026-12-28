#!/bin/sh
# _esp_build.sh - #62 (z80-tkboard ESP-WROOM-02 WiFi) のビルド一式。
#   ssh を 1 回しか張れない前提(memory: rocky9-ssh-flaky)なので、
#   ここに全部まとめて nohup で走らせ、out.txt/DONE をポーリングする。
set -x
exec > "$HOME/tmp/out.txt" 2>&1
rm -f "$HOME/tmp/DONE"
PATH=$HOME/z80pack/sdcc/4.5.0/bin:$PATH
export PATH

echo "=== 1. tizix (ARCH=z80-tkboard) ==="
cd $HOME/z80pack/tizix || exit 1
make ARCH=z80-tkboard 2>&1 | tail -40

echo "=== 2. 生成物のサイズ ==="
ls -l build/arch/z80-tkboard/user/net.bin build/arch/z80-tkboard/user/wifi.bin 2>&1
ls -l arch/z80-tkboard/boot.rom arch/z80-tkboard/sdcard.img 2>&1
grep -E "l__CODE|_CODE " build/arch/z80-tkboard/user/net.map 2>/dev/null | head -3

echo ALLDONE
touch "$HOME/tmp/DONE"
