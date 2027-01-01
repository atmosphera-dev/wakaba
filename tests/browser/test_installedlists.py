#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Mock-only checks for observing an installed program and preserving its launcher."""

import os
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest.mock import Mock, patch

import installedlists
import test_lists


class Node:
    def __init__(self, name='', *, role=0, visible=True, children=(), pid=0):
        self.name, self.role, self.visible = name, role, visible
        self.children, self.pid = children, pid

    def __iter__(self):
        return iter(self.children)

    def getState(self):
        return types.SimpleNamespace(contains=lambda state: self.visible)

    def getRole(self):
        return self.role

    def get_process_id(self):
        return self.pid


class InstalledTests(unittest.TestCase):
    def tree(self, nodes):
        return types.SimpleNamespace(
            STATE_VISIBLE=1, ROLE_FRAME=2,
            Registry=types.SimpleNamespace(getDesktop=lambda index: nodes))

    def test_only_the_owned_process(self):
        warning = Node("Wakaba can't block ads and trackers")
        owned = Node(pid=10, children=[Node(role=2)])
        other = Node(pid=11, children=[Node(role=2, children=[warning])])
        with patch.dict(sys.modules, pyatspi=self.tree([other, owned])):
            self.assertEqual(installedlists.notice_of(10), {'ready': True, 'text': ''})

    def test_visible_warning(self):
        text = "Wakaba can't block ads and trackers"
        app = Node(pid=10, children=[Node(role=2, children=[Node(text)])])
        with patch.dict(sys.modules, pyatspi=self.tree([app])):
            self.assertEqual(installedlists.notice_of(10), {'ready': True, 'text': text})

    def test_hidden_warning(self):
        warning = Node("Wakaba can't block ads and trackers", visible=False)
        app = Node(pid=10, children=[Node(role=2, children=[warning])])
        with patch.dict(sys.modules, pyatspi=self.tree([app])):
            self.assertEqual(installedlists.notice_of(10), {'ready': True, 'text': ''})

    def test_missing_tree_is_not_success(self):
        with patch.dict(sys.modules, pyatspi=self.tree([])):
            self.assertEqual(installedlists.notice_of(10), {'ready': False, 'text': ''})

    def test_launcher_is_not_resolved_by_the_test(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / 'actual').write_text('program')
            launcher = root / 'launcher'
            launcher.symlink_to(root / 'actual')
            process = Mock(pid=12)
            process.poll.return_value = 0
            with patch.object(installedlists, 'as_user', return_value=[]), \
                 patch.object(installedlists.subprocess, 'Popen', return_value=process) as start:
                run = installedlists.InstalledWakaba(root / 'home', launcher, 'http://site/')
                self.addCleanup(run.end)
                self.assertEqual(start.call_args.args[0], [str(launcher), 'http://site/'])
                self.assertEqual(start.call_args.kwargs['env']['TMPDIR'], str(root / 'home/tmp'))

    def test_close_only_owned_window(self):
        run = installedlists.InstalledWakaba.__new__(installedlists.InstalledWakaba)
        run.pid, run.process = 12, Mock()
        run.process.poll.return_value = None
        run.process.wait.return_value = 0
        with patch.object(installedlists, 'niri', side_effect=[
            [{'id': 4, 'pid': 99}, {'id': 5, 'pid': 12}], None
        ]) as niri:
            self.assertEqual(run.stop(), 0)
            self.assertEqual(niri.call_args_list[1].args,
                             ('action', 'close-window', '--id', '5'))

    def test_network_reentry_preserves_installed_option(self):
        class Reentered(Exception):
            pass

        arguments = ['test_lists.py', '--installed', '/path/launcher']
        with patch.object(sys, 'argv', arguments), patch.dict(os.environ, {}, clear=True), \
             patch.object(test_lists, 'enter_network', side_effect=Reentered):
            with self.assertRaises(Reentered):
                test_lists.main()
            self.assertEqual(arguments[1:], ['--installed', '/path/launcher'])


if __name__ == '__main__':
    unittest.main()
