# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later

import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent / "browser"))

from memoryowners import OURS, RELEASED, Copy, copies_in, process_kind
from proofchecks import (SCANS, at_rest, proof_exit_code, require_complete_scan,
                         require_stored_outcome, retry_click, scan_memory, scan_until_complete,
                         windows_owned_by)
from test_program import listening_sockets
import test_profiles as profiles
import test_profileflow_memory as profileflow
from test_profiles import Wakaba


class BrowserProofs(unittest.TestCase):
    def test_constructor_uses_its_explicit_probe_and_preserves_options(self):
        for probe, options, prefix, values in (
                ("/first/profileprobe", {}, [], ["0", "0"]),
                (Path("/second/profileprobe"), dict(seconds=7, idle=11),
                 [], ["7", "11"]),
                ("/third/profileprobe", dict(seconds=13, idle=17, cores="0,2"),
                 ["taskset", "-c", "0,2"], ["13", "17"])):
            with self.subTest(probe=probe), tempfile.TemporaryDirectory() as directory:
                home = Path(directory)
                with mock.patch.object(profiles.subprocess, "Popen") as popen, \
                        mock.patch.object(profiles.threading, "Thread") as thread:
                    app = Wakaba(home, probe=probe, **options)
                    try:
                        self.assertEqual(popen.call_args.args[0],
                                         prefix + [probe, str(home / "wakaba")] + values)
                        thread.assert_called_once_with(target=app.read, daemon=True)
                        thread.return_value.start.assert_called_once_with()
                    finally:
                        app.close()

    def test_what_a_page_found_counts_in_any_order(self):
        self.assertEqual(profiles.found_in([profiles.FOUND, "stored"]), profiles.FOUND)
        self.assertEqual(profiles.found_in(["stored", profiles.FOUND]), profiles.FOUND)
        self.assertEqual(profiles.found_in(["stored", profiles.NOTHING, profiles.FOUND]),
                         profiles.NOTHING)
        self.assertIsNone(profiles.found_in(["stored", "typed 4"]))

    def test_constructor_requires_a_probe(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises(TypeError):
                Wakaba(Path(directory))

    def test_helper_imports_preserve_argv_without_running_a_suite(self):
        for module in ("test_profiles", "test_profileflow_memory"):
            with self.subTest(module=module):
                script = f"""
import importlib
import sys
from unittest import mock
sys.path.insert(0, {str(Path(__file__).resolve().parent / "browser")!r})
sentinel = ["import-proof", "probe-sentinel", "test-sentinel"]
sys.argv = sentinel.copy()
with mock.patch("unittest.main", side_effect=AssertionError("suite ran during import")):
    imported = importlib.import_module({module!r})
assert sys.argv == sentinel, sys.argv
assert not hasattr(imported, "PROBE")
print("argv unchanged")
"""
                result = subprocess.run([sys.executable, "-B", "-c", script],
                                        capture_output=True, text=True, timeout=15)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout, "argv unchanged\n")

    def test_native_shutdown_crash_cannot_be_reported_as_success(self):
        probe = Wakaba.__new__(Wakaba)
        probe.wait = mock.Mock(side_effect=AssertionError("ended before stopped"))
        probe.close = mock.Mock()
        probe.process = mock.Mock(returncode=-6)
        probe.errors = io.StringIO("Detected dangling raw_ptr in unretained")
        with self.assertRaisesRegex(AssertionError, "ended before stopped"):
            probe.stopped()
        probe.close.assert_not_called()

    def test_stopped_receipt_does_not_hide_a_bad_exit(self):
        probe = Wakaba.__new__(Wakaba)
        probe.wait = mock.Mock()
        probe.close = mock.Mock()
        probe.process = mock.Mock()
        probe.process.wait.return_value = -11
        probe.pid, probe.seen = 100, []
        self.assertEqual(probe.stopped(), -11)
        probe.close.assert_called_once()

    def test_incomplete_proof_is_skipped_but_never_hides_failure(self):
        for successful, skipped, expected in (
                (True, [], 0), (True, [("scan", "unread")], 77),
                (False, [], 1), (False, [("scan", "unread")], 1)):
            with self.subTest(successful=successful, skipped=skipped):
                result = mock.Mock(skipped=skipped)
                result.wasSuccessful.return_value = successful
                self.assertEqual(proof_exit_code(result), expected)

    def test_scan_is_repeated_until_complete_and_forgets_no_match(self):
        for answers, expected, waits in (
                ([([], [])], ([], []), 0),
                ([(["match"], ["ending process"]), ([], [])], (["match"], []), 1),
                ([([], ["a"])] * (SCANS - 1) + [([], ["last"])], ([], ["last"]), SCANS - 1)):
            with self.subTest(answers=answers), mock.patch("time.sleep") as wait:
                self.assertEqual(scan_until_complete(mock.Mock(side_effect=answers)), expected)
                self.assertEqual(wait.call_count, waits)

    def test_folder_counts_when_it_has_come_to_rest(self):
        for looks, expected in (("a", "a"), ("abbbbbb", "b"), ("ababac", "c")):
            clock = [0.0]
            left = list(looks)
            with self.subTest(looks=looks), \
                    mock.patch("time.monotonic", lambda: clock[0]), \
                    mock.patch("time.sleep", lambda _: clock.__setitem__(0, clock[0] + 1)):
                self.assertEqual(at_rest(lambda: left.pop(0) if left[1:] else left[0], 60, 5), expected)
                self.assertGreaterEqual(clock[0], 5)
                self.assertEqual(len(left), 1)
        clock, changes = [0.0], iter(range(1000))
        with mock.patch("time.monotonic", lambda: clock[0]), \
                mock.patch("time.sleep", lambda _: clock.__setitem__(0, clock[0] + 1)), \
                self.assertRaisesRegex(AssertionError, "never came to rest"):
            at_rest(lambda: next(changes), 60, 5)

    def test_incomplete_memory_scan_cannot_pass(self):
        require_complete_scan([])
        with self.assertRaises(unittest.SkipTest):
            require_complete_scan(["renderer: Permission denied"])

    def test_process_kinds_with_and_without_zero_bytes(self):
        for command, kind in (
                (b"/usr/bin/wakaba\0--lang=en", "browser"),
                (b"wakaba\0--type=renderer\0--lang=en", "renderer"),
                (b"wakaba --type=renderer --lang=en", "renderer"),
                (b"wakaba\0--type=utility\0--utility-sub-type=network.mojom.NetworkService",
                 "utility network")):
            with self.subTest(command=command):
                self.assertEqual(process_kind(command), kind)

    def test_owners_of_copies_in_memory(self):
        def header(holders, room):
            return struct.pack("<iIq", holders, 0, room)

        def free(following):
            return struct.pack("<QQ", following, ~following & (2 ** 64 - 1))

        wide = "the lava diary".encode("utf-16-le")
        plain = b"the lava diary"
        heap, network = "", "utility network"
        for content, region, process, owners in (
                # Held by Qt, alone and in the middle of something longer.
                (header(1, 40) + wide, heap, "browser", [OURS]),
                (header(3, 60) + b"x\0" * 21 + wide, heap, "browser", [OURS]),
                (header(1, 40) + plain, heap, "browser", [OURS]),
                # Given back, also as the last one in the list of the free blocks.
                (free(0x7f00) + wide, heap, "browser", [RELEASED]),
                (free(0) + wide, heap, "browser", [RELEASED]),
                # A header of something that ends before the text, or that nobody holds.
                (header(1, 4) + wide, heap, "browser", ["Alloy's own"]),
                (header(0, 40) + wide, heap, "browser", ["Alloy's own"]),
                # A message of Alloy, with two numbers that look like a header.
                (header(16, 56) + struct.pack("<II", 46, 38) + plain, heap, "browser",
                 ["Alloy's own"]),
                (bytes(16) + plain, heap, "browser", ["Alloy's own"]),
                (header(1, 40) + wide, "/memfd:JSGCHeap:QtQml (deleted)", "browser", [OURS]),
                (plain, "/memfd:shared-memory-region (deleted)", "browser",
                 ["Alloy's memfd:shared-memory-region"]),
                (plain, "[stack]", "browser", ["left on the stack"]),
                (header(1, 40) + wide, heap, network, ["Alloy's utility network"]),
                (header(1, 40) + wide.ljust(80) + free(0) + plain, heap, "browser",
                 [RELEASED, OURS]),
                (b"nothing of it", heap, "browser", [])):
            with self.subTest(content=content, region=region, process=process):
                found = copies_in(content.ljust(200, b"\0"), 0x1000, region, "lava diary", process)
                self.assertEqual([copy.owner for copy in found], owners)
                self.assertTrue(all(copy.process == process for copy in found))

    def test_a_copy_of_ours_counts_whatever_else_could_not_be_read(self):
        def seen(*owners):
            return {"lava": [Copy("browser", owner, "utf-16", 0x10, b"") for owner in owners]}

        unread = ["unread mapping"]
        for answers, fails, left in (
                ([(seen(), [])], False, []),
                ([(seen(RELEASED), [])], False, []),
                ([(seen(OURS), [])], True, None),
                # It is gone in the search that could read everything.
                ([(seen(OURS), unread), (seen(), [])], True, None),
                ([(seen(RELEASED, OURS), unread)] * SCANS, True, None),
                ([(seen(), unread), (seen(RELEASED), [])], False, []),
                ([(seen(), unread)] * SCANS, False, unread)):
            app = mock.Mock()
            app.search_owners.side_effect = answers
            case = profileflow.PageMemory("test_lock_all")
            with self.subTest(answers=answers), mock.patch("time.sleep"):
                if fails:
                    with self.assertRaisesRegex(AssertionError, "Wakaba keeps the text"):
                        case.assert_not_ours(app, {"text": "lava"})
                else:
                    self.assertEqual(case.assert_not_ours(app, {"text": "lava"}), left)

    def test_copies_of_several_searches_are_not_added_up(self):
        copies = {"lava": [Copy("browser", RELEASED, "utf-16", 0x10, b"")] * 2}
        app = mock.Mock()
        app.search_owners.side_effect = [(copies, ["unread mapping"]), (copies, [])]
        with mock.patch("time.sleep"):
            found, unread = profileflow.PageMemory("test_lock_all").search(app, {"text": "lava"})
        self.assertEqual((found["text"][RELEASED], unread), (2, []))

    def test_profileflow_absence_classifies_incomplete_scans_after_findings(self):
        for found, unread, expected in (
                ([], [], 0), ([], ["unread mapping"], 77),
                (["retained password"], [], 1),
                (["retained password"], ["unread mapping"], 1)):
            with self.subTest(found=found, unread=unread):
                app = mock.Mock()
                app.search.return_value = found, unread
                check = profileflow.ProfileFlowMemory()
                case = unittest.FunctionTestCase(
                    lambda: check.assert_absent(app, "password", "submitted"))
                with mock.patch("time.sleep"):
                    result = unittest.TextTestRunner(stream=io.StringIO()).run(case)
                self.assertEqual(proof_exit_code(result), expected)
                if found:
                    self.assertIn("retained copies", result.failures[0][1])
                self.assertEqual(app.search.call_args_list,
                                 [mock.call("password")] * (SCANS if unread else 1))

    def test_profileflow_positive_control_requires_complete_evidence_and_a_match(self):
        for found, unread, expected in (
                (["control"], [], 0), ([], [], 1),
                (["control"], ["unread mapping"], 77),
                ([], ["unread mapping"], 77)):
            with self.subTest(found=found, unread=unread):
                app = mock.Mock()
                app.ready.return_value = app
                app.process.poll.return_value = 0
                app.process.wait.return_value = 0
                last = SCANS if unread else 1
                app.search.side_effect = [([], [])] * 4 + [(found, unread)] * last
                case = profileflow.ProfileFlowMemory("test_submitted_password_is_not_retained")
                with mock.patch.object(profileflow, "PROBE", "explicit-probe", create=True), \
                        mock.patch.object(profileflow.support, "Wakaba", return_value=app), \
                        mock.patch("time.sleep"):
                    result = unittest.TextTestRunner(stream=io.StringIO()).run(case)
                self.assertEqual(proof_exit_code(result), expected)
                self.assertEqual(app.search.call_count, 4 + last)
                self.assertIn(mock.call("kept"), app.wait.call_args_list)
                if expected == 0:
                    app.process.wait.assert_called_once_with(profiles.PATIENCE)
                else:
                    self.assertNotIn(mock.call("stop"), app.send.call_args_list)
                app.close.assert_called_once_with()

    def test_profileflow_cli_unusable_probes_fail_instead_of_skipping(self):
        script = Path(__file__).resolve().parent / "browser/test_profileflow_memory.py"
        with tempfile.TemporaryDirectory() as directory:
            for probe in (str(Path(directory) / "nonexistent-probe"), "/bin/false"):
                with self.subTest(probe=probe):
                    result = subprocess.run([sys.executable, "-B", str(script), probe],
                                            capture_output=True, text=True, timeout=15)
                    self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
                    self.assertIn("FAILED", result.stderr)

    def test_profileflow_entry_point_exposes_skips_without_hiding_failures(self):
        browser = Path(__file__).resolve().parent / "browser"
        for successful, skipped, expected in (
                (True, [], 0), (True, [("scan", "incomplete")], 77),
                (False, [("scan", "incomplete")], 1)):
            with self.subTest(successful=successful, skipped=skipped):
                script = f"""
import runpy
import sys
from types import SimpleNamespace
from unittest import mock
sys.path.insert(0, {str(browser)!r})
sys.argv = ["profileflow", "explicit-probe"]
result = SimpleNamespace(wasSuccessful=lambda: {successful!r}, skipped={skipped!r})
with mock.patch("unittest.main", return_value=SimpleNamespace(result=result)):
    runpy.run_path({str(browser / "test_profileflow_memory.py")!r}, run_name="__main__")
"""
                result = subprocess.run([sys.executable, "-B", "-c", script],
                                        capture_output=True, text=True, timeout=15)
                self.assertEqual(result.returncode, expected, result.stdout + result.stderr)

    def test_mapping_errors_are_incomplete_and_do_not_hide_later_matches(self):
        maps = ["0-4 r--p 0 00:00 0 /unread", "4-8 r--p 0 00:00 0 /readable"]
        for operation, error in (("seek", OSError("cannot seek")),
                                 ("read", OSError("cannot read")),
                                 ("seek", ValueError("bad offset")),
                                 ("seek", OverflowError("large offset"))):
            with self.subTest(operation=operation, error=error):
                memory = mock.Mock()
                memory.read.side_effect = [error, b"lava"] if operation == "read" else [b"lava"]
                if operation == "seek":
                    memory.seek.side_effect = [error, None]
                places, unread = scan_memory(memory, maps, {"utf-8": b"lava"}, "renderer")
                self.assertEqual(len(places), 1)
                self.assertEqual(places[0]["at"], "0x4")
                self.assertEqual(places[0]["process"], "renderer")
                self.assertEqual(len(unread), 1)
                self.assertIn("/unread", unread[0])
                self.assertIn("0-4", unread[0])
                with self.assertRaises(unittest.SkipTest):
                    require_complete_scan(unread)

    def test_short_mapping_reads_keep_matches_but_are_incomplete(self):
        for content in (b"", b"lava"):
            with self.subTest(content=content):
                places, unread = scan_memory(io.BytesIO(content),
                        ["0-8 r--p 0 00:00 0 /short"], {"utf-8": b"lava"}, "browser")
                self.assertEqual(len(places), bool(content))
                self.assertEqual(len(unread), 1)
                self.assertIn(f"{len(content)} of 8", unread[0])
                with self.assertRaises(unittest.SkipTest):
                    require_complete_scan(unread)

    def test_pages_that_cannot_be_read(self):
        """Behind a guard page is nothing. Any other page that can't be read is missing."""
        page, guard = 4096, 1 << 58
        content = {0: b"lava".rjust(page), page: b"stone".ljust(page),
                   4 * page: b"lava".ljust(page)}
        for name, entries, missing in (("guards", [0, 0, guard, guard, 0], 0),
                                       ("one is none", [0, 0, guard, 1 << 63, 0], 1)):
            for whole in (OSError("cannot read"), b"short"):
                with self.subTest(name, whole=whole):
                    memory = mock.Mock()
                    memory.at = 0

                    def read(size, memory=memory, whole=whole):
                        if size > page:
                            if isinstance(whole, OSError):
                                raise whole
                            return whole
                        if memory.at not in content:
                            raise OSError("cannot read")
                        return content[memory.at]

                    memory.seek.side_effect = lambda at, memory=memory: setattr(memory, "at", at)
                    memory.read.side_effect = read
                    pagemap = io.BytesIO(b"".join(entry.to_bytes(8, "little") for entry in entries))
                    places, unread = scan_memory(
                        memory, [f"0-{5 * page:x} rw-p 0 00:00 0"],
                        {"over two pages": b"lavastone", "alone": b"lava"}, "browser", pagemap)
                    self.assertEqual([(place["form"], place["at"]) for place in places],
                                     [("over two pages", "0xffc"), ("alone", "0xffc"),
                                      ("alone", "0x4000")])
                    self.assertEqual(len(unread), missing)
                    if missing:
                        self.assertIn("1 pages", unread[0])

    def test_only_named_kernel_mappings_are_excluded(self):
        memory = mock.Mock()
        memory.read.return_value = b"lavalava"
        maps = [f"0-8 r--p 0 00:00 0 {name}" for name in
                ("[vvar]", "[vvar_vclock]", "[vsyscall]", "[vdso]", "[vvar-copy]", "/ordinary")]
        maps += ["0-8 ---p 0 00:00 0 /not-readable"]
        places, unread = scan_memory(memory, maps, {"utf-8": b"lava"}, "browser")
        self.assertEqual(unread, [])
        require_complete_scan(unread)
        self.assertEqual(memory.read.call_count, 3)
        self.assertEqual([place["in"] for place in places],
                         ["[vdso]", "[vdso]", "[vvar-copy]", "[vvar-copy]",
                          "/ordinary", "/ordinary"])
        self.assertEqual([place["at"] for place in places], ["0x0", "0x4"] * 3)

    def test_bad_profile_values_cannot_pass(self):
        require_stored_outcome("Locked", None, "expected")
        require_stored_outcome("Unlocked", "expected", "expected")
        require_stored_outcome("Unlocked", None, "expected", True)
        for state, observed, locked in (
                ("Unlocked", "unexpected", False), ("Unlocked", "unexpected", True),
                ("Unlocked", None, False), ("Unlocking", None, False)):
            with self.subTest(state=state, observed=observed, locked=locked):
                with self.assertRaises(AssertionError):
                    require_stored_outcome(state, observed, "expected", locked)

    def test_click_retry_ends_without_an_acknowledgement(self):
        clock = [0]
        clicks = []
        def wait(seconds):
            clock[0] += seconds
        with self.assertRaises(AssertionError):
            retry_click(lambda: clicks.append(True), lambda: False, 5,
                        clock=lambda: clock[0], wait=wait)
        self.assertEqual(len(clicks), 2)
        retry_click(lambda: self.fail("already acknowledged"), lambda: True, 5)

    def test_process_count_is_not_window_count(self):
        windows = [{"id": 1, "pid": 10}, {"id": 2, "pid": 20}, {"id": 3, "pid": 10}]
        self.assertEqual([w["id"] for w in windows_owned_by(windows, 10)], [1, 3])
        self.assertEqual(windows_owned_by(windows[:1], 10), [windows[0]])

    def test_only_owned_listeners_count(self):
        with tempfile.TemporaryDirectory() as directory:
            proc = Path(directory)
            fd = proc / "10/fd"
            fd.mkdir(parents=True)
            (fd / "3").symlink_to("socket:[42]")
            (proc / "net").mkdir()
            (proc / "net/tcp").write_text(
                "header\n0: local-one remote 0A 0 0 0 0 0 42\n"
                "1: unrelated remote 0A 0 0 0 0 0 99\n"
                "2: connected remote 01 0 0 0 0 0 42\n")
            (proc / "net/tcp6").write_text("header\n")
            self.assertEqual(listening_sockets([10], proc), {"local-one"})
            self.assertEqual(listening_sockets([], proc), set())


if __name__ == "__main__":
    unittest.main()
