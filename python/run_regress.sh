#!/bin/sh
# run_regress.sh - tizix 回帰スイート一括実行
#
#   使い方(tizix のルートから):
#       sh python/run_regress.sh            … 現在のビルドでテストだけ回す
#       sh python/run_regress.sh --build    … make してから回す
#       sh python/run_regress.sh --clean    … make cleandisk(mkfs からやり直し)してから回す
#
#   各テストのログは build/regress/<YYYYMMDD>/<name>.log(日付で古さを判断して捨てる)。
#   最後に PASS/FAIL の一覧と総合結果を出す(全部 PASS で終了コード 0)。
set -u

TIZIX=${TIZIX_ROOT:-$(pwd)}
# #73: ./configure が書いた config.mk があれば、ツールの場所を PATH に足す
#   (ここでは make -C arch/… や tzcc を直に呼ぶので、ルート Makefile の
#   -include config.mk を通らない)。
if [ -f "$TIZIX/config.mk" ]; then
    TZ_EXTRA_PATH=$(sed -n 's/^TZ_EXTRA_PATH *= *//p' "$TIZIX/config.mk")
    [ -n "$TZ_EXTRA_PATH" ] && PATH=$TZ_EXTRA_PATH:$PATH && export PATH
    SDCC_BIN=$(sed -n 's/^SDCC_BIN *= *//p' "$TIZIX/config.mk")
    [ -n "$SDCC_BIN" ] && export SDCC_BIN
fi
LOGDIR=$TIZIX/build/regress/$(date +%Y%m%d)
mkdir -p "$LOGDIR"

case "${1:-}" in
    # ★cleandisk は drivei.dsk(FAT 側)しか作り直さない。**カーネルが載るのは
    #   drivea.dsk** で、そちらは `all: $(DISK) $(FATDSK)` の $(DISK) 側。
    #   cleandisk だけだと kernel.ihx は再ビルドされるのに起動ディスクへ
    #   書かれず、**直したはずのカーネルが載っていない**状態でテストが走る
    #   (#38 でこれに嵌まり、修正済みのはずのバグを追いかけた)。必ず make も回す。
    --clean) echo "=== make cleandisk + make ==="
             make -C "$TIZIX" cleandisk || exit 1
             make -C "$TIZIX"           || exit 1 ;;
    --build) echo "=== make ===";           make -C "$TIZIX" || exit 1 ;;
esac

# cpmsim を使う pty テスト。順序は「速いもの・素性の確かなものから」。
TESTS="test_cmds_all test_pwd_cd test_vfs_step8 test_vfs_step9 test_vfs_step10 \
       test_5b_pipe test_sed test_dev_dd test_spawn test_ovl test_xblk test_vi \
       test_sh_hist test_ls_format test_pipe_kill test_5a_waitwake test_calli test_args test_rx test_rx_cksum test_kill_blocks test_kill_head \
       test_core test_net_modem test_telnet_echo"

rc=0
echo "=== regression ==="
for t in $TESTS; do
    printf '%-18s ' "$t"
    if timeout 400 python3 "$TIZIX/python/$t.py" > "$LOGDIR/$t.log" 2>&1; then
        echo "PASS"
    else
        echo "FAIL  ($LOGDIR/$t.log)"
        grep '^\[FAIL' "$LOGDIR/$t.log" | head -5 | sed 's/^/      /'
        rc=1
    fi
done

# ゲスト内では中身を突き合わせられないので、生ブロックデバイスの読み出しは
# ホスト側でイメージとバイト比較する(test_dev_dd の後に走らせること)。
echo "=== /dev raw read: host byte-compare ==="
if sh "$TIZIX/python/run_dev_dd_check.sh"; then :; else rc=1; fi

# DRIVER.BIN は 0x9000 から 4096B しか載らない。溢れてもリンクは通り、
# 実行時に末尾の関数へ飛んだ瞬間に落ちる ── ビルドの度に見ておく。
echo "=== driver size guard (l__CODE must be <= 0x1000) ==="
DMAP="$TIZIX/build/arch/z80-z80pack/user/driver.map"
if [ -f "$DMAP" ]; then
    L=$(awk '$2=="l__CODE"{print $1}' "$DMAP")
    if [ -n "$L" ] && [ "$((0x$L))" -le 4096 ]; then
        echo "  l__CODE=0x$L  OK"
    else
        echo "  l__CODE=0x$L  OVER 4096 -- drv_printf 等が載らず sh が無言でハングする"
        rc=1
    fi
else
    echo "  (driver.map が無い。make してから)"
fi
# #87: z80-tkboard は block1 の末尾 0x9F00-0x9FFF を FT245 受信リングに使うので、
# DRIVER は 0xF00 未満でなければならない(越えると受信バイトが DRIVER のコードを壊す)。
ZDMAP="$TIZIX/build/arch/z80-tkboard/user/driver.map"
if [ -f "$ZDMAP" ]; then
    L=$(awk '$2=="l__CODE"{print $1}' "$ZDMAP")
    if [ -n "$L" ] && [ "$((0x$L))" -le 3840 ]; then
        echo "  z80-tkboard l__CODE=0x$L  OK (<= 0xF00)"
    else
        echo "  z80-tkboard l__CODE=0x$L  OVER 0xF00 -- 0x9F00 からの受信リングと重なる"
        rc=1
    fi
fi

# 共有 src/ を少し太らせると、**z80pack より先に z80-tkboard の ROM(32KB)が溢れる**
# (z80-tkboard は SD/SPI ドライバをカーネルに持つぶん約 1.1KB 重い。task.md #71)。
# 上のテストは z80pack でしか回らないので、ここでカーネル ROM だけ作って見張る。
# user/ のビルドは要らない(boot.rom は kernel.ihx だけに依存)。
echo "=== z80-tkboard ROM guard (kernel must fit 0x8000) ==="
if OUT=$(make -C "$TIZIX/arch/z80-tkboard" boot.rom 2>&1); then
    # boot.rom が最新だと make は何も言わないので、空きは kernel.ihx から毎回数える
    # (空きが十数バイトしか無い時期があるので、毎回見えるようにしておく)。
    python3 - "$TIZIX/build/arch/z80-tkboard/obj/kernel.ihx" <<'PY'
import sys
m = 0
for l in open(sys.argv[1]):
    l = l.strip()
    if l.startswith(":") and l[7:9] == "00":
        m = max(m, int(l[3:7], 16) + int(l[1:3], 16))
print("  ROM image end 0x%04X / ROM limit 0x8000  (free %d B)" % (m, 0x8000 - m))
PY
else
    echo "$OUT" | grep -E "ROM limit|too small|rror" | head -3 | sed 's/^/  /'
    echo "  z80-tkboard のカーネルが ROM に入らない(共有 src/ を太らせた?)"
    rc=1
fi

# tzcc 単体の実行テスト(tests/ok_*.c を cpmsim で動かし出力を比較)。tizix の
# コマンドは全部 tzcc でビルドされるので、コンパイラの退行はここで先に見る。
# 以前は誰も回しておらず、cpmsim の場所がずれて全件 FAIL のまま放置されていた(#84)。
echo "=== tzcc runtest ==="
if OUT=$(make -C "$TIZIX/tzcc" runtest 2>&1); then
    echo "$OUT" | grep "^PASS=" | sed 's/^/  /'
else
    echo "$OUT" | grep -E "^PASS=|^failed:|FAIL " | head -6 | sed 's/^/  /'
    rc=1
fi

# z80-tkboard, the real board, on tzemu (docs/tzemu.md): the SD card, FT245 receive and ESP (bit-banged UART) paths, which
# z80pack does not have.  Skipped without the emulator (make tzemu) or with REGRESS_SKIP_Z80BOARD=1.
if [ -x "$TIZIX/arch/z80-tkboard/tzemu-system-z80" ] && [ -z "${REGRESS_SKIP_Z80BOARD:-}" ]; then
    echo "=== z80-tkboard (tzemu) ==="
    if make -C "$TIZIX/arch/z80-tkboard" > "$LOGDIR/z80board_make.log" 2>&1; then
        for t in test_cmds_all test_args test_rx test_rx_cksum test_core test_esp_net; do
            printf '  %-16s ' "$t"
            if TIZIX_ARCH=z80-tkboard timeout 400 python3 "$TIZIX/python/$t.py" z80-tkboard \
                    > "$LOGDIR/zb_$t.log" 2>&1; then
                echo "PASS"
            else
                echo "FAIL  ($LOGDIR/zb_$t.log)"
                rc=1
            fi
        done
    else
        echo "  make ARCH=z80-tkboard が失敗($LOGDIR/z80board_make.log)"
        rc=1
    fi
else
    echo "=== z80-tkboard (tzemu) === SKIP: $([ -n "${REGRESS_SKIP_Z80BOARD:-}" ] && echo "REGRESS_SKIP_Z80BOARD is set" || echo "no arch/z80-tkboard/tzemu-system-z80 (make tzemu)")"
fi

# スロット方式(PLAT_FLAT32)のアーキで回すテスト。m68k-mega と esp32-wroom-32e は
# 共有 src/ の同じコード(kexec・syscall・スケジューラの C 側)を通るので、一覧も 1 つにする。
# z80 と共通のテストで、tzpaths が TIZIX_ARCH を見て各シミュレータを起動する。
#   入れていないもの: test_spawn / test_ovl / test_xblk / test_calli / test_5a_waitwake
#   (z80 の追加ブロック・オーバーレイ・krun_wait・blk/wak を使う。こちらには無い機能)
FLAT32_TESTS="test_args test_ls_format test_ps_m68k test_pwd_cd test_sh_hist \
              test_vfs_step8 test_vfs_step9 test_vfs_step10 test_5b_pipe \
              test_cmds_all test_dev_dd test_sed test_pipe_kill test_vi test_rx test_rx_cksum \
              test_mbox test_lfn test_tzsh test_core"

# m68k-mega(m68ksim)。リリース対象の 3 アーキ目。REGRESS_SKIP_M68K=1 で省略できる。
# m68ksim は下の make が作る(rocket68 のソースがあれば)。以前は「m68ksim が既にある」ことを
# 条件にしていて、新しく clone したツリー(Docker #74 で確認)では区間ごと黙って飛ばしていた。
# 飛ばすときは理由を出す。
M68K_SKIP=
if [ -n "${REGRESS_SKIP_M68K:-}" ]; then
    M68K_SKIP="REGRESS_SKIP_M68K が立っている"
elif ! command -v m68k-elf-gcc > /dev/null 2>&1; then
    M68K_SKIP="m68k-elf-gcc が無い"
elif [ ! -x "$TIZIX/arch/m68k-mega/m68ksim" ] && [ ! -d "$TIZIX/arch/m68k-mega/rocket68/src" ]; then
    M68K_SKIP="m68ksim も rocket68 のソースも無い(arch/m68k-mega/rocket68)"
fi
if [ -n "$M68K_SKIP" ]; then
    echo "=== m68k-mega (m68ksim) === SKIP: $M68K_SKIP"
else
    echo "=== m68k-mega (m68ksim) ==="
    if make -C "$TIZIX/arch/m68k-mega" > "$LOGDIR/m68k_make.log" 2>&1; then
        for t in $FLAT32_TESTS; do
            printf '  %-16s ' "$t"
            if TIZIX_ARCH=m68k-mega timeout 400 python3 "$TIZIX/python/$t.py" m68k-mega \
                    > "$LOGDIR/m68k_$t.log" 2>&1; then
                echo "PASS"
            else
                echo "FAIL  ($LOGDIR/m68k_$t.log)"
                rc=1
            fi
        done
    else
        echo "  make -C arch/m68k-mega が失敗($LOGDIR/m68k_make.log)"
        rc=1
    fi
fi

# The tests stop QEMU when they are done.  If the guest is writing at that moment (the shell saves its history), a 4KB
# block of the flash is left erased, and the tests after it fail.  So each ESP32 test starts on the disk make built.
fresh_flash() {
    dd if="$TIZIX/build/arch/$1/obj/disk.img" of="$TIZIX/build/arch/$1/obj/flash.bin" bs=1048576 seek=1 conv=notrunc 2>/dev/null
}

# esp32-wroom-32e(Espressif QEMU、-machine esp32。#108)。REGRESS_SKIP_ESP32=1 で省略できる。
# m68k-mega と同じ PLAT_FLAT32 のポートなので、同じテストを回す。ツールチェインと QEMU は
# PATH に要る(rocky9 では ~/bin)。無ければ理由を出して飛ばす。
# ★QEMU は境界違反の 32bit アクセスも IRAM へのバイトアクセスも素通しする(実機は例外)。
#   ここが通っても実機の保証にはならない(task.md #108)。
ESP_SKIP=
if [ -n "${REGRESS_SKIP_ESP32:-}" ]; then
    ESP_SKIP="REGRESS_SKIP_ESP32 が立っている"
elif ! command -v xtensa-esp32-elf-gcc > /dev/null 2>&1; then
    ESP_SKIP="xtensa-esp32-elf-gcc が無い"
elif ! command -v qemu-system-xtensa > /dev/null 2>&1; then
    ESP_SKIP="qemu-system-xtensa が無い"
fi
if [ -n "$ESP_SKIP" ]; then
    echo "=== esp32-wroom-32e (QEMU) === SKIP: $ESP_SKIP"
else
    echo "=== esp32-wroom-32e (QEMU) ==="
    if make -C "$TIZIX/arch/esp32-wroom-32e" > "$LOGDIR/esp32_make.log" 2>&1; then
        for t in $FLAT32_TESTS test_esp32d test_multislot test_dev_gpio test_subcore; do
            printf '  %-16s ' "$t"
            fresh_flash esp32-wroom-32e
            if TIZIX_ARCH=esp32-wroom-32e timeout 400 python3 "$TIZIX/python/$t.py" esp32-wroom-32e \
                    > "$LOGDIR/esp32_$t.log" 2>&1; then
                echo "PASS"
            else
                echo "FAIL  ($LOGDIR/esp32_$t.log)"
                rc=1
            fi
        done
    else
        echo "  make -C arch/esp32-wroom-32e が失敗($LOGDIR/esp32_make.log)"
        rc=1
    fi
fi

# esp32-s3(Espressif QEMU、-machine esp32s3)。esp32-wroom-32e と同じテスト。
# REGRESS_SKIP_ESP32S3=1 で省略できる。
ESPS3_SKIP=
if [ -n "${REGRESS_SKIP_ESP32S3:-}" ]; then
    ESPS3_SKIP="REGRESS_SKIP_ESP32S3 が立っている"
elif ! command -v xtensa-esp32s3-elf-gcc > /dev/null 2>&1; then
    ESPS3_SKIP="xtensa-esp32s3-elf-gcc が無い"
elif ! command -v qemu-system-xtensa > /dev/null 2>&1; then
    ESPS3_SKIP="qemu-system-xtensa が無い"
fi
if [ -n "$ESPS3_SKIP" ]; then
    echo "=== esp32-s3 (QEMU) === SKIP: $ESPS3_SKIP"
else
    echo "=== esp32-s3 (QEMU) ==="
    if make -C "$TIZIX/arch/esp32-s3" > "$LOGDIR/esp32s3_make.log" 2>&1; then
        for t in $FLAT32_TESTS test_esp32d test_multislot test_dev_gpio test_subcore; do
            printf '  %-16s ' "$t"
            fresh_flash esp32-s3
            if TIZIX_ARCH=esp32-s3 timeout 400 python3 "$TIZIX/python/$t.py" esp32-s3 \
                    > "$LOGDIR/esp32s3_$t.log" 2>&1; then
                echo "PASS"
            else
                echo "FAIL  ($LOGDIR/esp32s3_$t.log)"
                rc=1
            fi
        done
    else
        echo "  make -C arch/esp32-s3 が失敗($LOGDIR/esp32s3_make.log)"
        rc=1
    fi
fi

echo "=== result: $([ $rc -eq 0 ] && echo ALL PASS || echo FAIL) ==="
exit $rc
