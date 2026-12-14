"""Ensure release builds keep the shared, pinned SDK graph on both boards."""
import configparser
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def values(value):
    return [line.strip() for line in value.splitlines() if line.strip() and not line.lstrip().startswith(("#", ";"))]


def archives(base):
    pins = re.compile(r"https://github\.com/bitbank2/(AnimatedGIF|JPEGDEC)\.git#([0-9a-f]{40})")
    result = []
    replaced = []
    for item in base:
        match = pins.fullmatch(item)
        if match:
            project, revision = match.groups()
            item = f"https://github.com/bitbank2/{project}/archive/{revision}.zip"
            replaced.append(project)
        result.append(item)
    if sorted(replaced) != ["AnimatedGIF", "JPEGDEC"]:
        raise ValueError("Recheck the source and revision of both bundled decoder archives")
    return result


class CrossLoopProfiles(unittest.TestCase):
    def setUp(self):
        self.ini = configparser.RawConfigParser(strict=False)
        for name in ("platformio.ini", "platformio.crossloop.ini"):
            with (ROOT / name).open(encoding="utf8") as source:
                self.ini.read_file(source)

    def test_exact_base_libraries_and_decoder_revisions(self):
        expected = archives(values(self.ini["base"]["lib_deps"]))
        selected = values(self.ini["crossloop"]["lib_deps"])
        self.assertEqual(selected, expected)
        self.assertEqual(len(selected), len(set(selected)))

    def test_personal_target_inheritance(self):
        profiles = {"x4pro": "x4pro-gh_release", "x3": "x3-personal"}
        self.assertEqual(self.ini["platformio"]["default_envs"].replace(" ", ""),
                         "crossloop-x4pro,crossloop-x3")
        for board, parent in profiles.items():
            section = self.ini[f"env:crossloop-{board}"]
            self.assertEqual(section["extends"], "env:" + parent)
            self.assertEqual(section["lib_deps"], "${crossloop.lib_deps}")
            self.assertEqual(values(section["build_flags"]),
                             ["${env:"+parent+".build_flags}", "-DCROSSLOOP_DREAM_OS=1"])
            flags = values(self.ini["env:"+parent]["build_flags"])
            self.assertEqual([f for f in flags if f.startswith("-DFREEINK_DEVICE_")],
                             ["-DFREEINK_DEVICE_"+board.upper()+"=1"])

    def test_unpinned_decoder_is_rejected(self):
        deps = values(self.ini["base"]["lib_deps"])
        with self.assertRaises(ValueError):
            archives([i.split("#")[0] if "JPEGDEC.git#" in i else i for i in deps])


if __name__ == "__main__":
    unittest.main()
