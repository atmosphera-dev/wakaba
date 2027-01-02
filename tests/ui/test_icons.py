# SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Check the names used by the UI and the preview against Icon.qml."""

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


def icon_names(source):
    # Include conditional bindings and their continuation lines. Only an Icon's
    # name denotes a drawing; other items have unrelated name properties.
    bindings = re.findall(r"\b(?:glyph|trailingGlyph|modeGlyph|tabGlyphOf):"
                          r"([^,\n]*(?:\n\s*[?:][^,\n]*)*)", source)
    bindings.extend(re.findall(r"\b(?:glyphOf|glyphs):([^\n]*(?:\n\s*[?:][^\n]*)*)",
                               source.replace(",\n", ", ")))
    for body in re.findall(r"\bIcon\s*\{((?:[^{}]|\{[^{}]*\})*)\}", source):
        bindings.extend(re.findall(r"\bname:([^\n]*(?:\n\s*[?:][^\n]*)*)", body))
    values = "\n".join(bindings)
    # Exclude site keys and page comparisons in the preview's lookup tables.
    values = re.sub(r'===\s*"[^"]+"|(?<=[{,])\s*"[^"]+"\s*:', "", values)
    return set(re.findall(r"""["']([a-zA-Z]\w*)["']""", values))


class Icons(unittest.TestCase):
    def test_drawings(self):
        source = (ROOT / "src/ui/Icon.qml").read_text()
        drawings = set(re.findall(r'^\s+(\w+): "M[^"]+"', source, re.MULTILINE))
        # Reserved for the search and zoom controls on the goodies branch.
        used = {"find", "minus"}
        for folder in (ROOT / "src", ROOT / "tests/ui/fakes"):
            for path in folder.rglob("*.qml"):
                used.update(icon_names(path.read_text()))
        self.assertEqual(used, drawings)


if __name__ == "__main__":
    unittest.main()
