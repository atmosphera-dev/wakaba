#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

"""Makes the fonts in src/ui/fonts from the Latin subsets of the original fonts.

Not part of the build; needs fontTools and brotli. Each result keeps the outlines
of its source. It gets a name of its own, because the license reserves some of the
original names and because an installed font of the same name could be used
instead. It lists the exact weights the look uses, so that Qt can choose them.
"""

import argparse
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.ttLib.tables._f_v_a_r import NamedInstance

FONTS = [
    ("dm.woff2", "Wakaba Sans", [400, 500, 550, 600, 650, 700, 750, 800]),
    ("serif.woff2", "Wakaba Serif", [400, 730]),
    ("jetbrains-mono-latin.woff2", "Wakaba Mono", [400, 520, 600, 700]),
]

WINDOWS = (3, 1, 0x409)
# Family, style, unique id, full name, PostScript name, and the variants of those.
NAMING_IDS = (1, 2, 3, 4, 6, 16, 17, 21, 22, 25)


def rename(font, family):
    names = font["name"]
    for name_id in NAMING_IDS:
        names.removeNames(nameID=name_id)
    compact = family.replace(" ", "")
    for name_id, text in (
        (1, family),
        (2, "Regular"),
        (3, compact),
        (4, family),
        (6, compact + "-Regular"),
    ):
        names.setName(text, name_id, *WINDOWS)


def list_weights(font, weights):
    instances = []
    for weight in weights:
        instance = NamedInstance()
        label = "Regular" if weight == 400 else f"W{weight}"
        instance.subfamilyNameID = font["name"].addMultilingualName({"en": label}, font, mac=False)
        instance.coordinates = {"wght": float(weight)}
        instances.append(instance)
    font["fvar"].instances = instances


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="folder with the original .woff2 files")
    parser.add_argument("target", type=Path, help="folder for the .ttf files")
    options = parser.parse_args()

    for file_name, family, weights in FONTS:
        font = TTFont(options.source / file_name, recalcTimestamp=False)
        rename(font, family)
        list_weights(font, weights)
        font.flavor = None
        font.save(options.target / (family.replace(" ", "") + ".ttf"))


if __name__ == "__main__":
    main()
