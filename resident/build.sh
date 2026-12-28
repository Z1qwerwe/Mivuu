#!/bin/sh
# Build a matched HOME package in isolation. Never write to a console.
set -eu
cd "$(dirname "$0")/.."
root=$PWD
dest=${1:-"$root/build-resident/Mivuu"}
revision=a50bf165f04f91c1bcf8a9384f773d4855cf50e1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
luma="$work/Luma3DS"
git clone -q --no-local --depth 1 --branch v13.5 "${LUMA_DIR:-https://github.com/LumaTeam/Luma3DS.git}" "$luma"
test "$(git -C "$luma" rev-parse HEAD)" = "$revision"
git -C "$luma" apply "$root/resident/luma.patch"
cp resident/resident_home.inc "$luma/sysmodules/loader/source/"
make HOME_APP=1 -j8
make RESIDENT=1 -j8
python3 resident/package.py build-resident/payload
make -C "$luma" -j8 MIVUU_LAYOUT="$root/build-resident/payload"
mkdir -p "$dest/3ds/Mivuu"
cp build-home/Mivuu.3dsx build-resident/payload/home.bin build-resident/payload/home.romfs "$dest/3ds/Mivuu/"
cp "$luma/boot.firm" "$dest/"
cp "$luma/LICENSE" "$dest/LICENSE.Luma3DS"
cp resident/LICENSE.libctru resident/README.md resident/install.py "$dest/"
git -C "$luma" archive --prefix=Luma3DS/ --format=tar.gz -o "$work/Luma3DS.tar.gz" HEAD
cp "$work/Luma3DS.tar.gz" resident/luma.patch resident/resident_home.inc source/home_flag.h resident/home_titles.h build-resident/payload/home_layout.h "$dest/"
cd "$dest"
shasum -a 256 boot.firm 3ds/Mivuu/Mivuu.3dsx 3ds/Mivuu/home.bin 3ds/Mivuu/home.romfs > SHA256SUMS
shasum -a 256 -c SHA256SUMS
python3 - <<'PY'
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
with ZipFile('./Mivuu.zip', 'w', ZIP_DEFLATED) as z:
    for name in ('boot.firm', 'SHA256SUMS', 'install.py', 'README.md', 'LICENSE.Luma3DS',
                 'LICENSE.libctru', 'Luma3DS.tar.gz', 'luma.patch', 'resident_home.inc',
                 'home_layout.h', 'home_titles.h', 'home_flag.h', '3ds/Mivuu/Mivuu.3dsx',
                 '3ds/Mivuu/home.bin', '3ds/Mivuu/home.romfs'):
        z.write(name, 'Mivuu/' + name)
PY
