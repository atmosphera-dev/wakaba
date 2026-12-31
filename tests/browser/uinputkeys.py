# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Opt-in kernel keyboard input for an isolated niri test session."""

import importlib.util
import os
import shutil

from test_program import niri


def input_skip_reason():
    if os.environ.get('WAKABA_TEST_UINPUT') != '1':
        return 'Kernel keyboard tests are opt-in: set WAKABA_TEST_UINPUT=1 in a test session.'
    if not os.environ.get('WAYLAND_DISPLAY') or not os.environ.get('NIRI_SOCKET'):
        return 'Kernel keyboard tests need a niri Wayland session.'
    if not shutil.which('niri'):
        return 'Kernel keyboard tests need the niri command.'
    if not os.access('/dev/uinput', os.W_OK):
        return 'Kernel keyboard tests need write access to /dev/uinput.'
    if importlib.util.find_spec('evdev') is None:
        return 'Kernel keyboard tests need the Python evdev module.'
    return None


def has_wakaba_focus(pid):
    window = niri('focused-window')
    return bool(window) and window.get('pid') == pid


def require_wakaba_focus(pid):
    if not has_wakaba_focus(pid):
        raise AssertionError('Wakaba does not have keyboard focus; keyboard input stopped.')


class KernelKeyboard:
    def __init__(self, device, codes, event_key):
        self.device = device
        self.codes = codes
        self.event_key = event_key
        self.stopped = False

    @classmethod
    def open(cls):
        from evdev import UInput, ecodes

        device = UInput(
            {ecodes.EV_KEY: list(range(ecodes.KEY_ESC, ecodes.KEY_PAUSE + 1))},
            name='Wakaba quit-test keyboard',
            bustype=ecodes.BUS_USB,
        )
        codes = {
            'ctrl': ecodes.KEY_LEFTCTRL,
            'q': ecodes.KEY_Q,
            'F10': ecodes.KEY_F10,
            'Down': ecodes.KEY_DOWN,
            'Return': ecodes.KEY_ENTER,
        }
        return cls(device, codes, ecodes.EV_KEY)

    def press(self, pid, *keys):
        if self.stopped:
            raise AssertionError('Keyboard input stopped after losing Wakaba focus.')
        codes = [self.codes[key] for key in keys]
        held = []
        try:
            for code in codes:
                try:
                    require_wakaba_focus(pid)
                except Exception:
                    self.stopped = True
                    raise
                self.device.write(self.event_key, code, 1)
                held.append(code)
                self.device.syn()
        finally:
            # Never leave a modifier down, even if focus changed during the chord.
            for code in reversed(held):
                self.device.write(self.event_key, code, 0)
                self.device.syn()

    def close(self):
        self.device.close()
