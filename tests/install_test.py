import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "resident"))
import install


class TestInstall(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.sd = Path(tmp.name) / "sd"
        self.package = Path(tmp.name) / "package"
        for name in install.FILES + install.RETIRE + (Path("boot.3dsx"), install.APP / "settings.txt"):
            for folder, data in [(self.sd, b"FIRM-old"), (self.package, b"FIRM-new")]:
                (folder / name).parent.mkdir(parents=True, exist_ok=True)
                (folder / name).write_bytes(data)
        (self.package / "SHA256SUMS").write_text("".join(
            f"{install.digest(self.package / name)}  {name}\n" for name in install.FILES))
        (self.sd / "luma").mkdir()
        (self.sd / "luma/config.ini").write_text("autoboot_mode = off\nenable_game_patching = 1\n")
        self.initial = self.snapshot()

    def snapshot(self):
        return {p.relative_to(self.sd): p.read_bytes() for p in self.sd.rglob("*")
                if p.is_file() and not p.relative_to(self.sd).parts[0].startswith("Mivuu-backup-")}

    def test_install(self):
        install.install(self.package, self.sd)
        self.assertEqual(self.initial, self.snapshot())
        install.install(self.package, self.sd, True)
        backup, = self.sd.glob("Mivuu-backup-*")
        for name in install.FILES + install.RETIRE:
            self.assertEqual((backup / (str(name) + ".bak")).read_bytes(), self.initial[name])
        self.assertEqual([self.sd / install.FILES[0]], list(self.sd.glob("3ds/**/*.3dsx")))
        for name in install.RETIRE:
            self.assertFalse((self.sd / name).exists())
        for name in install.FILES:
            self.assertEqual((self.sd / name).read_bytes(), b"FIRM-new")
        for name in (Path("boot.3dsx"), install.APP / "settings.txt", Path("luma/config.ini")):
            self.assertEqual(self.initial[name], (self.sd / name).read_bytes())

    def test_bad_package(self):
        (self.package / "boot.firm").write_bytes(b"FIRM-bad")
        with self.assertRaises(ValueError):
            install.install(self.package, self.sd, True)
        self.assertEqual(self.snapshot(), self.initial)

    def test_failed_firmware_swap(self):
        replace = install.os.replace
        def fail(src, dst):
            if src.name == "boot.firm":
                raise OSError("simulated failure")
            replace(src, dst)
        with patch.object(install.os, "replace", fail), self.assertRaises(OSError):
            install.install(self.package, self.sd, True)
        self.assertEqual(self.snapshot(), self.initial)


if __name__ == "__main__":
    unittest.main()
