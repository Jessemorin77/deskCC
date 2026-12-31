#!/usr/bin/env bash
# Pack a finished build (idf.py build) into a folder a Windows user can run without ESP-IDF.
# Usage: package.sh BUILD_DIR OUT_DIR
set -euo pipefail
build=$1 out=$2
here=$(cd "$(dirname "$0")" && pwd)
# update.bat hard-codes these offsets; stop if the build ever disagrees
for want in "--flash_mode dio --flash_freq 40m --flash_size 16MB" "0x2000 bootloader/bootloader.bin" \
            "0x8000 partition_table/partition-table.bin" "0x10000 deskcc.bin"; do
  grep -qxF -- "$want" "$build/flash_args" || { echo "flash_args changed, update update.bat: $want"; exit 1; }
done
grep -q "^CONFIG_SPIRAM_SPEED_200M=y" "$build/../sdkconfig" || { echo "PSRAM is not at 200 MHz (wrong ESP-IDF version?)"; exit 1; }
mkdir -p "$out/files"
cp "$build/bootloader/bootloader.bin" "$build/partition_table/partition-table.bin" "$build/deskcc.bin" "$out/files/"
cp "$here/update.bat" "$out/Update DeskCC board.bat"
tmp=$(mktemp -d)
curl -sSfL -o "$tmp/e.zip" https://github.com/espressif/esptool/releases/download/v4.11.0/esptool-v4.11.0-windows-amd64.zip
python3 - "$tmp/e.zip" "$out/files" <<'PY'
import sys, zipfile, os
z = zipfile.ZipFile(sys.argv[1])
for n, o in (("esptool.exe", "esptool.exe"), ("LICENSE", "esptool-LICENSE.txt")):
    open(os.path.join(sys.argv[2], o), "wb").write(z.read("esptool-windows-amd64/" + n))
PY
