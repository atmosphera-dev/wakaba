# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Check what the program says, without matching comments or identifiers."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def check_wording(lupdate):
    src = Path(__file__).resolve().parents[1] / 'src'
    # The page watcher runs inside Chromium, not in Qt's JavaScript engine.
    scripts = [p for p in src.rglob('*.js') if p != src / 'page/pagewatcher.js']
    with tempfile.TemporaryDirectory() as folder:
        catalog = Path(folder) / 'wakaba.ts'
        subprocess.run([lupdate, '-extensions', 'cpp,h,qml', src, *scripts, '-ts', catalog],
                       check=True)
        texts = ET.parse(catalog).findall('.//message/source')
    if not texts:
        sys.exit('No translatable text found')
    for source in texts:
        if re.search(r'\b(kids?|child)\b', source.text or '', re.IGNORECASE):
            sys.exit(f'Age label in translatable text: {source.text}')


if __name__ == '__main__':
    check_wording(sys.argv[1])
