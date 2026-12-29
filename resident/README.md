# Mivuu as the HOME Menu

This experimental package lets Mivuu stay open while a game runs. Press HOME to pause, browse the grid, then press HOME again to resume. Selecting another game asks before closing the first one. Save progress before confirming **Switch**. A short Power press opens the power screen. Press HOME to dismiss it or tap **Power Off** to shut down.

**This is a draft for hardware testing.** It replaces the SD card’s boot.firm with a custom build of Luma3DS 13.5. A failed boot can leave both screens black. Have GodMode9 and a working card reader ready, and keep a known-good boot.firm on your computer. The installation makes no NAND changes.

## Before installing

- Use a New 3DS family system that boots Luma from SD. Earlier builds launched, suspended, resumed and switched games on one Japanese New 3DS XL. New 3DS, New 2DS XL, other regions and the persistent setting still need physical testing. Old 3DS and Old 2DS are excluded.
- Verify you can start GodMode9 and Homebrew Launcher. Back up your SD card. This package replaces custom firmware modifications you might already have.
- Turn off the old Mivuu autostart and HOME button plugin first. In Luma configuration enable game patching and set homebrew autoboot to Off. Keep your existing boot.3dsx. Use the ordinary Mivuu install instructions only for the separate standard build.
- Extract Mivuu.zip on your computer. Choose the mounted SD root, not the Nintendo 3DS folder. Use a package built from trusted source. The checksums detect accidental damage.

## Install and choose a menu

1. From the extracted Mivuu folder, run the first command below with your SD path. It only checks the package and card. The second command backs up the affected files and installs the package. Use `py` on Windows if needed, for example `py install.py E:\\ --apply`.

   ```sh
   python3 install.py /Volumes/SD
   python3 install.py /Volumes/SD --apply
   ```

2. Keep the dated Mivuu-backup folder. Safely eject the card and start the console. **Nintendo HOME is selected initially.** Open Homebrew Launcher and choose **Mivuu**. Complete first-run setup if prompted.
3. Press **X → Settings → HOME Menu → Mivuu**, confirm with A, then restart. The choice persists across boots. To turn it off, choose **Nintendo HOME** and restart. You can always reopen Mivuu from Homebrew Launcher to turn it back on.

The installer keeps your settings, themes, game data, boot.3dsx and Luma configuration. It archives the earlier duplicate launcher and clears both the old trial marker and the persistent flag when installing or upgrading. There is one launcher entry. The two matching files home.bin and home.romfs in its folder run the HOME applet. Update all four package files together.

## Emergency exit

**In GodMode9, delete only `[0:] SDCARD/3ds/Mivuu/home.enabled` and reboot.** You can also remove that file with a card reader. The loader never recreates it. No settings reset is needed. A persistent flag does not expire after a crash.

If the firmware itself cannot start, restore the known-good boot.firm at the SD root using a reader. The dated backup stores the previous firmware as boot.firm.bak. To roll back a full installation, restore the previous files to their matching paths without the .bak suffix. Leave activation flags out for a Nintendo HOME boot.

## What still needs testing

- The published v5 tag points to build 42. The distributed v5 launcher reports build 48. We need the matching source before integrating its UI and update workflow. This branch reads installed theme backgrounds and music and preserves unknown settings. It does not implement v5 smoothing or the shop.
- Test a cold boot twice, disable and re-enable, then delete the flag independently. Check normal game launch, both LCDs during pause and resume, cancelling and confirming a switch, stereo, sleep, Power during a game, and browser return. Browser and Notifications launches have frozen on hardware. Treat both as experimental.
- DS software, extended-memory games, application jumps, system settings and system applets still require testing. Report the console model, region, firmware version and steps. Review logs for private data before sharing them.

## Testing Nintendo system applets

Open Notifications, press X for **Original**, then return to Mivuu with HOME. Test the Internet Browser separately. The resident build passes a 768-byte default argument block and retries temporary APT failures for up to 100 intervals of 10 ms per stage. A foreground browser can stay open indefinitely.

If an applet hangs, recover the console and copy `3ds/Mivuu/resident-applet.log` before opening another system applet. This file survives reboot and records APT results, foreground IDs and registration state without message contents or URLs. A normal game launch does not overwrite it.

## Checking the display during a switch

1. Suspend a game, select a second title, cancel the prompt, and resume the first game. Cancelling must leave it running.
2. Suspend again and confirm **Switch**. The selected tile should animate before both screens fade completely to black. Watch for a split frame, the old prompt or a second flash of the grid. The close can take a moment while both screens remain black.
3. Return to HOME, switch back, and repeat with the 3D slider on. A display timeout should cancel the switch with the first game still suspended.
4. While a game is paused, press Power. Both panels should fade over the theme without sliding across either screen. B and A should leave the page open. Press HOME to fade back to the grid.

## Build from source

Install devkitARM, libctru, citro2d/3d, the 3DS mbedTLS port, makerom, firmtool, Git, Python 3 and shasum. Run `./resident/build.sh` from the project root. It clones the pinned Luma3DS v13.5 commit into a temporary directory and applies the included loader patch. Set LUMA_DIR to a local clone with that tag for offline builds. The build does not touch an SD card. The output is `build-resident/Mivuu/Mivuu.zip`. Plain `make` builds the standard launcher.

The loader only considers Luma’s six regional HOME IDs (Japan, USA, Europe, China, Korea and Taiwan) on New hardware in SD mode with game patching enabled and autoboot off. It checks for exactly eight bytes `MIVUUON1` in home.enabled, checks the RomFS size and verifies the code layout and CRC. Missing or invalid flags select Nintendo HOME. A process creation error falls back to the original title. Failures after process creation require manual recovery.

The archive includes the Luma source, license, loader patch, resident_home.inc and generated headers. To rebuild the firmware, extract Luma3DS.tar.gz, apply luma.patch from the Luma root, copy resident_home.inc into sysmodules/loader/source and run make with MIVUU_LAYOUT pointing to the absolute directory containing the three headers. The APT code derives from devkitPro/libctru commit b6a148795aa173d5708ddf8352bc6411c1671fad under LICENSE.libctru.

Run the host tests from the repository root.

```sh
for test in home_mode system_applet session capture langtest; do
    cc -Isource "tests/$test.c" -o "/tmp/mivuu-$test" && "/tmp/mivuu-$test" || exit 1
done
python3 -B tests/install_test.py
```

The optional emulator fixture from `sh tests/build-resident-fixture.sh` simulates two titles and APT transfers. Never put the fixture on hardware.
