#!/usr/bin/env python3
"""Install a matched Mivuu package on a mounted SD. Leave Nintendo HOME selected."""
import argparse
from datetime import datetime
from hashlib import sha256
from pathlib import Path
import os
import shutil
import tempfile

APP = Path("3ds/Mivuu")
FILES = (APP / "Mivuu.3dsx", APP / "home.romfs", APP / "home.bin", Path("boot.firm"))
# The earlier test launcher must no longer appear in Homebrew Launcher.
RETIRE = (APP / "home.enabled", APP / "try-home.once", Path("3ds/MivuuNative/MivuuNative.3dsx"))


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def install(package, sd, apply=False):
    sd = sd.resolve()
    package = package.resolve()
    require(sd != package and (sd / "boot.firm").is_file() and (sd / "boot.3dsx").is_file(),
            "Choose the SD root with Luma and Homebrew Launcher installed.")
    config = (sd / "luma/config.ini").read_text(encoding="utf-8-sig")
    settings = dict(tuple(s.strip() for s in line.split("=", 1))
                    for line in config.splitlines() if "=" in line and not line.lstrip().startswith(("#", ";")))
    require(settings.get("autoboot_mode") == "off" and settings.get("enable_game_patching") == "1",
            "Disable legacy autostart and enable game patching in Luma first.")
    hashes = {}
    for line in (package / "SHA256SUMS").read_text().splitlines():
        checksum, name = line.split(None, 1)
        hashes[Path(name)] = checksum
    for name in FILES:
        require(digest(package / name) == hashes.get(name), f"Package mismatch for {name}")
    for name in FILES + RETIRE:
        dst = sd / name
        require(dst.resolve() == dst and (not dst.exists() or dst.is_file()), f"Unexpected path {dst}")
    require((sd / "boot.firm").read_bytes()[:4] == b"FIRM" and
            (package / "boot.firm").read_bytes()[:4] == b"FIRM", "Invalid firmware header")
    print("SD card", sd)
    for name in FILES:
        print("Install", name)
    for name in RETIRE:
        if (sd / name).exists():
            print("Archive", name)
    if not apply:
        print("Check passed. Add --apply to install with a backup.")
        return
    backup = sd / ("Mivuu-backup-" + datetime.now().strftime("%Y%m%d-%H%M%S"))
    backup.mkdir()
    print("Keep this backup", backup)
    with tempfile.TemporaryDirectory(dir=sd) as tmp:
        stage = Path(tmp)
        for name in FILES:
            (stage / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(package / name, stage / name)
            require(digest(stage / name) == hashes[name], f"SD write failed for {name}")
        changes = RETIRE + FILES
        for name in changes:
            if (sd / name).exists():
                dest = backup / (str(name) + ".bak")
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(sd / name, dest)
                require(digest(dest) == digest(sd / name), f"Backup failed for {name}")
        (sd / APP).mkdir(parents=True, exist_ok=True)
        changed = []
        try:
            for name in changes:
                if name in RETIRE:
                    if not (sd / name).exists():
                        continue
                    (sd / name).unlink()
                else:
                    os.replace(stage / name, sd / name)
                changed.append(name)
                if name in FILES:
                    require(digest(sd / name) == hashes[name], f"Verification failed for {name}")
        except BaseException:
            for name in reversed(changed):
                saved = backup / (str(name) + ".bak")
                if saved.exists():
                    shutil.copyfile(saved, stage / "restore")
                    os.replace(stage / "restore", sd / name)
                else:
                    (sd / name).unlink()
            raise
    print("Installed. Open Mivuu from Homebrew Launcher and choose Settings > HOME Menu.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sd", type=Path, help="Mounted SD root")
    parser.add_argument("--apply", action="store_true", help="Back up and install after checking")
    args = parser.parse_args()
    try:
        install(Path(__file__).parent, args.sd, args.apply)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Install stopped. {error}\n")
