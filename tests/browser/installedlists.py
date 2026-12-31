# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Observe the installed program through its window, not a test-only entry point."""

import importlib.util
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

from ownnetwork import as_user
from test_program import niri, wait_for, with_own_runtime_folder


def skip_reason():
    if not os.environ.get('NIRI_SOCKET') or not os.environ.get('WAYLAND_DISPLAY'):
        return 'Installed-package list tests need a niri Wayland desktop.'
    if not shutil.which('niri') or importlib.util.find_spec('pyatspi') is None:
        return 'Installed-package list tests need niri and Python AT-SPI bindings.'
    return None


def notice_of(pid):
    """Read only this process's visible accessibility tree; never operate other apps."""
    import pyatspi

    result = {'ready': False, 'text': ''}

    def visit(item):
        if not item.getState().contains(pyatspi.STATE_VISIBLE):
            return
        if item.getRole() == pyatspi.ROLE_FRAME:
            result['ready'] = True
        if "can't block ads and trackers" in item.name:
            result['text'] = item.name
        for child in item:
            visit(child)

    for app in pyatspi.Registry.getDesktop(0):
        if app.get_process_id() == pid:
            for window in app:
                visit(window)
    return result


class InstalledWakaba:
    def __init__(self, home, program, address=None):
        self.home = Path(home)
        self.home.mkdir()
        temporary = self.home / 'tmp'
        temporary.mkdir()
        environment = {
            name: value for name, value in os.environ.items()
            if name not in ('XDG_CONFIG_HOME', 'XDG_CACHE_HOME', 'XDG_DATA_HOME')
        }
        environment |= {'HOME': str(self.home), 'TMPDIR': str(temporary),
                        'QT_QPA_PLATFORM': 'wayland', 'QT_ACCESSIBILITY': '1'}
        # Otherwise a Wakaba that is open already would take the address.
        environment = with_own_runtime_folder(environment, self.home / 'run')
        self.environment = environment
        self.output = (self.home / 'stderr.txt').open('w')
        # Deliberately do not resolve program: its symlink is part of the installation.
        command = [*as_user(), str(program)]
        if address is not None:
            command.append(address)
        self.process = subprocess.Popen(command, cwd=self.home, env=environment,
                                        stdout=self.output, stderr=self.output)
        self.pid = self.process.pid

    def window(self):
        if self.process.poll() is not None:
            raise AssertionError(f'Wakaba exited with {self.process.returncode}')
        return next((one for one in niri('windows') if one['pid'] == self.pid), None)

    def notice(self):
        command = [*as_user(), sys.executable, '-B', str(Path(__file__).absolute()),
                   '--notice', str(self.pid)]
        result = subprocess.run(command, env=self.environment, text=True, capture_output=True,
                                check=True, timeout=30)
        found = json.loads(result.stdout)
        return found if found['ready'] else None

    def ready(self):
        wait_for(self.window, 'the installed Wakaba window')
        return wait_for(self.notice, 'the installed Wakaba accessibility tree')

    def stop(self):
        window = self.window()
        if window:
            niri('action', 'close-window', '--id', str(window['id']))
        return self.process.wait(timeout=30)

    def end(self):
        if self.process.poll() is None:
            try:
                self.stop()
            finally:
                if self.process.poll() is None:
                    self.process.kill()
                    self.process.wait()
        self.output.close()


if __name__ == '__main__':
    if sys.argv[1] != '--notice':
        raise SystemExit(2)
    print(json.dumps(notice_of(int(sys.argv[2]))))
