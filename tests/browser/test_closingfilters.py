#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Close, quit and lock while the first page still waits for the filter lists."""

import os
import subprocess
import sys
import tempfile


def main(program, holder):
    failed = False
    for action in ("window", "tab", "quit", "close"):
        with tempfile.TemporaryDirectory(prefix="closing-filters-") as folder:
            env = dict(os.environ, LD_PRELOAD=holder, WAKABA_TEST_FILTER_HOLD=folder)
            result = subprocess.run([program, f"waitsForTheLists:{action}"], env=env, timeout=300)
            failed = failed or result.returncode != 0
    return int(failed)


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:3]))
