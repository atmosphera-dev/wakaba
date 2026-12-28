#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Safety checks without creating a device or sending any keys."""

import os
import unittest
from unittest import mock

import uinputkeys
import test_quit


class TestInputPrerequisites(unittest.TestCase):
    def setUp(self):
        environment = mock.patch.dict(
            os.environ,
            {'WAKABA_TEST_UINPUT': '1', 'WAYLAND_DISPLAY': 'wayland-test',
             'NIRI_SOCKET': 'test-niri'},
            clear=True,
        )
        environment.start()
        self.addCleanup(environment.stop)
        for name, result in (
            ('uinputkeys.os.access', True),
            ('uinputkeys.shutil.which', '/usr/bin/niri'),
            ('uinputkeys.importlib.util.find_spec', object()),
        ):
            patch = mock.patch(name, return_value=result)
            patch.start()
            self.addCleanup(patch.stop)

    def test_ready(self):
        self.assertIsNone(uinputkeys.input_skip_reason())

    def test_requires_explicit_opt_in(self):
        for value in (None, '', '0', 'true'):
            with self.subTest(value=value):
                if value is None:
                    os.environ.pop('WAKABA_TEST_UINPUT', None)
                else:
                    os.environ['WAKABA_TEST_UINPUT'] = value
                self.assertIn('opt-in', uinputkeys.input_skip_reason())

    def test_requires_niri_session(self):
        for name in ('WAYLAND_DISPLAY', 'NIRI_SOCKET'):
            with self.subTest(name=name), mock.patch.dict(os.environ, {name: ''}):
                self.assertIn('niri Wayland', uinputkeys.input_skip_reason())

    def test_requires_niri_command(self):
        with mock.patch('uinputkeys.shutil.which', return_value=None):
            self.assertIn('niri command', uinputkeys.input_skip_reason())

    def test_requires_writable_uinput(self):
        with mock.patch('uinputkeys.os.access', return_value=False):
            self.assertIn('write access', uinputkeys.input_skip_reason())

    def test_requires_evdev(self):
        with mock.patch('uinputkeys.importlib.util.find_spec', return_value=None):
            self.assertIn('evdev', uinputkeys.input_skip_reason())


class TestKernelKeyboard(unittest.TestCase):
    def setUp(self):
        self.device = mock.Mock()
        self.keyboard = uinputkeys.KernelKeyboard(self.device, {'ctrl': 29, 'q': 16}, 1)

    @mock.patch('uinputkeys.niri', return_value={'pid': 123})
    def test_checks_focus_before_each_key(self, niri):
        timeline = mock.Mock()
        timeline.attach_mock(niri, 'focus')
        timeline.attach_mock(self.device, 'device')
        self.keyboard.press(123, 'ctrl', 'q')
        self.assertEqual(timeline.method_calls, [
            mock.call.focus('focused-window'),
            mock.call.device.write(1, 29, 1), mock.call.device.syn(),
            mock.call.focus('focused-window'),
            mock.call.device.write(1, 16, 1), mock.call.device.syn(),
            mock.call.device.write(1, 16, 0), mock.call.device.syn(),
            mock.call.device.write(1, 29, 0), mock.call.device.syn(),
        ])

    def test_wrong_or_missing_focus_sends_nothing(self):
        for window in (None, {}, {'pid': 456}):
            with self.subTest(window=window), mock.patch('uinputkeys.niri', return_value=window):
                keyboard = uinputkeys.KernelKeyboard(self.device, {'q': 16}, 1)
                with self.assertRaisesRegex(AssertionError, 'keyboard focus'):
                    keyboard.press(123, 'q')
                self.assertTrue(keyboard.stopped)
                self.assertEqual(self.device.method_calls, [])

    @mock.patch('uinputkeys.niri', side_effect=[{'pid': 123}, {'pid': 456}])
    def test_focus_loss_releases_modifier_and_stops_future_input(self, niri):
        with self.assertRaisesRegex(AssertionError, 'keyboard focus'):
            self.keyboard.press(123, 'ctrl', 'q')
        self.assertEqual(self.device.method_calls, [
            mock.call.write(1, 29, 1), mock.call.syn(),
            mock.call.write(1, 29, 0), mock.call.syn(),
        ])
        with self.assertRaisesRegex(AssertionError, 'stopped'):
            self.keyboard.press(123, 'q')
        self.assertEqual(niri.call_count, 2)
        self.assertEqual(self.device.write.call_count, 2)

    @mock.patch('uinputkeys.niri', side_effect=RuntimeError('compositor unavailable'))
    def test_focus_query_failure_sends_nothing(self, niri):
        with self.assertRaisesRegex(RuntimeError, 'compositor unavailable'):
            self.keyboard.press(123, 'q')
        self.assertTrue(self.keyboard.stopped)
        self.assertEqual(self.device.method_calls, [])

    def test_unknown_key_sends_nothing(self):
        with self.assertRaises(KeyError):
            self.keyboard.press(123, 'unknown')
        self.assertEqual(self.device.method_calls, [])

    def test_close(self):
        self.keyboard.close()
        self.device.close.assert_called_once_with()


class TestQuitGuards(unittest.TestCase):
    def test_cleanup_reaps_only_the_owned_process(self):
        for result in (None, 0):
            with self.subTest(result=result):
                run = mock.Mock()
                run.process.poll.return_value = result
                test_quit.TestQuit.stop_run(run)
                self.assertEqual(run.process.kill.call_count, int(result is None))
                run.process.wait.assert_called_once_with(timeout=30)

    @mock.patch('test_quit.KernelKeyboard.open')
    @mock.patch('test_quit.input_skip_reason', return_value='Not opted in.')
    def test_unittest_discovery_cannot_bypass_opt_in(self, reason, open_keyboard):
        with self.assertRaisesRegex(unittest.SkipTest, 'Not opted in'):
            test_quit.TestQuit.setUpClass()
        open_keyboard.assert_not_called()

    def test_later_cases_do_not_start_after_focus_loss(self):
        case = test_quit.TestQuit('test_empty_keys')
        case.keyboard = mock.Mock(stopped=True)
        with mock.patch('test_quit.tempfile.mkdtemp') as mkdtemp:
            with self.assertRaisesRegex(unittest.SkipTest, 'losing Wakaba focus'):
                case.setUp()
            mkdtemp.assert_not_called()

    @mock.patch('test_quit.KernelKeyboard.open', side_effect=OSError('device unavailable'))
    @mock.patch('test_quit.input_skip_reason', return_value=None)
    def test_unavailable_device_is_skipped(self, reason, open_keyboard):
        with self.assertRaisesRegex(unittest.SkipTest, 'device unavailable'):
            test_quit.TestQuit.setUpClass()


if __name__ == '__main__':
    unittest.main()
