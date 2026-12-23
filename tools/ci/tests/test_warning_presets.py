import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PRESETS = {
    preset["name"]: preset
    for preset in json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8"))["configurePresets"]
}


class WarningPresetTests(unittest.TestCase):
    def test_graphics_builds_with_the_settings_of_ci(self):
        self.assertEqual(PRESETS["graphics"]["cacheVariables"], PRESETS["ci"]["cacheVariables"])


if __name__ == "__main__":
    unittest.main()
