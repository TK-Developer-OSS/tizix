"""tizix ハーネス共通パス。

arch 分離(src/ と arch/$ARCH/)に伴い、cpmsim バイナリと FAT/boot ディスクは
arch/$ARCH/ 配下へ移動した。各テストスクリプトがパスを直書きしないよう、ここに
一元化する。環境変数 TIZIX_ARCH で切替(既定 z80-z80pack)。

使い方:
    import os, sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "python"))
    #   ↑ スクリプトが python/ の中なら "python" は付けない
    import tzpaths
    proc = subprocess.Popen(tzpaths.CPMSIM_CMD, cwd=tzpaths.CPMSIM_CWD, ...)
    tzpaths.wait_disk_ready(tzpaths.DRIVEB)
"""
import os
import subprocess
import sys
import time

TIZIX    = os.environ.get("TIZIX_ROOT", os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ARCH     = os.environ.get("TIZIX_ARCH", "z80-z80pack")
ARCH_DIR = os.path.join(TIZIX, "arch", ARCH)

DISKS_DIR = os.path.join(ARCH_DIR, "disks")
DRIVEA    = os.path.join(DISKS_DIR, "drivea.dsk")
DRIVEB    = os.path.join(DISKS_DIR, "drivei.dsk")      # the FAT volume (cpmsim: drive I)

# cpmsim は ARCH_DIR に置いた実体を、その場を cwd にして "-d disks" で起動する。
#   cpmsim.py がモデム役(net の相手)を付けてから自分を cpmsim に置き換える(exec)。
CPMSIM_CWD = ARCH_DIR
CPMSIM_CMD = [sys.executable, os.path.join(TIZIX, "python", "cpmsim.py"), "-d", "disks"]
DRIVEB_SIZE = 4177920

# z80-pc8801: 当面は cpmsim を流用(PC-8801 固有のハードは未実装の骨組み)。
#   disks/*.dsk は raw(D88 は実機/エミュレータ用に別に出る)。
#   ビルド系・カーネル・コマンドの回帰用で、PC-8801 ハードの検証にはならない。
if ARCH == "z80-pc8801":
    DRIVEB = os.path.join(DISKS_DIR, "driveb.dsk")
    DRIVEB_SIZE = None

# z80-tkboard: tzemu, our emulator of the board (docs/tzemu.md).  It boots the same ROM and SD card images as the real
#   board, so the pty tests (test_vi ...) go through the real SD/SPI driver.  Ctrl+C goes to the guest (signal=off).
if ARCH == "z80-tkboard":
    DRIVEB = os.path.join(ARCH_DIR, "sdcard.img")
    CPMSIM_CMD = ["./tzemu-system-z80", "-display", "none", "-monitor", "none", "-bios", "boot.rom",
                  "-drive", "if=sd,format=raw,file=sdcard.img",
                  "-chardev", "stdio,id=con,signal=off", "-serial", "chardev:con"]
    DRIVEB_SIZE = None

# m68k-mega: m68ksim(カーネル像 + FAT ディスク)。TIZIX_ARCH=m68k-mega で
#   z80 用の pty テストがそのまま m68ksim で回る(落ちたものがアーキ間の差)。
if ARCH == "m68k-mega":
    DRIVEB = os.path.join(TIZIX, "build", "arch", ARCH, "obj", "disk.img")
    CPMSIM_CMD = ["./m68ksim", "../../build/arch/m68k-mega/obj/kernel.bin", "../../build/arch/m68k-mega/obj/disk.img"]
    DRIVEB_SIZE = None

# esp32-wroom-32e: Espressif QEMU(-machine esp32)。flash 像 1 本にカーネルと FAT が
#   入っている(QEMU はこのファイルへ書き戻すので、m68k の disk.img と同じく状態が残る)。
#   stdio の chardev を UART0 に直結する(-nographic の mux を通さないので、XMODEM の
#   SOH = 0x01 が QEMU のエスケープ Ctrl-A に食われない)。
#   ★signal=off が要る。既定(signal=on)だと QEMU は端末の ISIG を残すので、pty へ
#     書いた Ctrl+C(0x03)を tty 層が食って入力キューごと捨て、ゲストに届かない
#     (test_sh_hist の「↑×20 → ^C」が効かず、次の検査が 1 段ずれて落ちた)。
if ARCH == "esp32-wroom-32e":
    DRIVEB = os.path.join(TIZIX, "build", "arch", ARCH, "obj", "flash.bin")
    CPMSIM_CMD = ["qemu-system-xtensa", "-display", "none", "-machine", "esp32",
                  "-drive", "file=../../build/arch/esp32-wroom-32e/obj/flash.bin,if=mtd,format=raw",
                  "-chardev", "stdio,id=con,signal=off", "-serial", "chardev:con",
                  "-monitor", "none"]
    DRIVEB_SIZE = None

# esp32-s3: Espressif QEMU(-machine esp32s3)。esp32-wroom-32e と同じ形(flash 像 1 本)。
if ARCH == "esp32-s3":
    DRIVEB = os.path.join(TIZIX, "build", "arch", ARCH, "obj", "flash.bin")
    CPMSIM_CMD = ["qemu-system-xtensa", "-display", "none", "-machine", "esp32s3",
                  "-drive", "file=../../build/arch/esp32-s3/obj/flash.bin,if=mtd,format=raw",
                  "-chardev", "stdio,id=con,signal=off", "-serial", "chardev:con",
                  "-monitor", "none"]
    DRIVEB_SIZE = None

# 実機(TIZIX_HW=<TCP ポート>): シミュレータの代わりに python/hwrelay.py を起動する。
#   hwrelay はそのポートで待ち受け、実機のシリアルを握っている中継(Windows なら
#   arch/<arch>/tools/hwbridge.ps1)がつないで来たら、標準入出力とソケットを素通しする。
#   中継はつながるたびに実機をリセットするので、テストから見ると「起動したての
#   シミュレータ」と同じに見える。ディスクは実機のフラッシュ / SD のまま(テストの
#   前に一度書いておく)。DRIVEB は待ち合わせに使うだけなので、ビルドした像のまま。
HW_PORT = os.environ.get("TIZIX_HW")
if HW_PORT:
    CPMSIM_CMD = ["python3", os.path.join(TIZIX, "python", "hwrelay.py"), HW_PORT]


def wait_disk_ready(path=DRIVEB, want_size=DRIVEB_SIZE, timeout=30.0):
    """FAT ディスクイメージの書き込みが落ち着くまでブロックする。

    `make` (mkfatdisk.sh) はページキャッシュ経由で書くため、\\\\rocky9 共有では
    write-back が遅れ、直後に起動した cpmsim が途中書きイメージを読む
    (FAT mount 失敗 / 偽 reboot)。sync 後、サイズと mtime が数サンプル
    変化しなくなるまでポーリングする。カーネルのバグではなくホスト側の競合。
    """
    subprocess.run(["sync"], check=False)
    t0 = time.time()
    last = None
    stable = 0
    while time.time() - t0 < timeout:
        try:
            st = os.stat(path)
        except FileNotFoundError:
            time.sleep(0.2)
            continue
        sig = (st.st_size, st.st_mtime_ns)
        if (want_size is None or st.st_size == want_size) and sig == last:
            stable += 1
            if stable >= 3:
                return True
        else:
            stable = 0
        last = sig
        time.sleep(0.2)
    return False
