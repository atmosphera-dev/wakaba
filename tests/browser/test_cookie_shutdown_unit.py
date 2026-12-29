# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
import unittest
from collections import Counter
from types import SimpleNamespace
from pathlib import Path
from unittest.mock import patch

import test_cookie_shutdown as fresh
import trace_cookie_shutdown as tracing
import analyze_cookie_shutdown as analysis


class FreshCookieCases(unittest.TestCase):
    def test_observed_class_forwards_its_explicit_probe_without_shared_state(self):
        calls = []

        class RecordingWakaba:
            def __init__(self, home, probe, **options):
                calls.append((home, probe, options))

        profiles = SimpleNamespace(Wakaba=RecordingWakaba)
        first_probe, second_probe = Path("/first/profileprobe"), Path("/second/profileprobe")
        first = fresh.observed_class(profiles, first_probe)
        second = fresh.observed_class(profiles, second_probe)
        home, journal = Path("private-home"), object()
        app = first(home, journal, seconds=7, idle=11, cores="0,2")
        second(home, journal)
        first(home, journal)
        self.assertIs(app.journal, journal)
        self.assertEqual(calls, [
            (home, first_probe, dict(seconds=7, idle=11, cores="0,2")),
            (home, second_probe, {}),
            (home, first_probe, {}),
        ])

    def test_all_cells_have_four_loaded_and_four_unloaded_runs(self):
        cases = fresh.cases(8)
        self.assertEqual(len(cases), 400)
        counts = Counter((c["method"], c["transition"], c["delay_ms"], c["loaded"]) for c in cases)
        self.assertEqual(len(counts), 100)
        self.assertEqual(set(counts.values()), {4})

    def test_readback_requires_cookie_and_both_stores(self):
        for method in fresh.METHODS:
            cookie = fresh.expected_cookie(method, "fresh")
            answer = dict(http_cookie=cookie, local="fresh", indexed="fresh",
                          document_cookie=cookie if method == "script" else "")
            self.assertTrue(fresh.readback_matches(method, "fresh", answer))
            for key in ("http_cookie", "local", "indexed"):
                self.assertFalse(fresh.readback_matches(method, "fresh", dict(answer, **{key: ""})))
            self.assertFalse(fresh.readback_matches(method, "fresh",
                                                   dict(answer, http_cookie=cookie + "; extra=x")))
            self.assertFalse(fresh.readback_matches(method, "fresh",
                                                   dict(answer, http_cookie=cookie + "old")))
        self.assertFalse(fresh.readback_matches("script", "fresh", dict(answer, http_cookie="stone=fresh")))

    def test_http_only_cookie_is_not_expected_in_document_cookie(self):
        answer = dict(http_cookie="school=fresh", local="fresh", indexed="fresh",
                      document_cookie="school=fresh")
        self.assertFalse(fresh.readback_matches("answer", "fresh", answer))
        answer["document_cookie"] = ""
        self.assertTrue(fresh.readback_matches("answer", "fresh", answer))

    def test_transitions_do_not_insert_a_flush_or_sleep(self):
        wanted = {
            "quit": [("send", "stop", {})],
            "lock": [("lock", "school"), ("send", "stop", {})],
            "last-page-quit": [("send", "all", dict(commands=[
                dict(do="close pages"), dict(do="stop")]))],
            "locking-quit": [("send", "all", dict(commands=[
                dict(do="lock", name="school"), dict(do="stop")]))],
            "unlocking-quit": [("lock", "school"), ("send", "all", dict(commands=[
                dict(do="unlock", name="school", password="secret"), dict(do="stop")]))],
        }
        for transition, expected in wanted.items():
            with self.subTest(transition=transition):
                calls = []
                app = SimpleNamespace(
                    pid=12, send=lambda do, **more: calls.append(("send", do, more)),
                    lock=lambda name: calls.append(("lock", name)),
                    wait=lambda what: calls.append(("wait", what)),
                    process=SimpleNamespace(wait=lambda _: 0),
                    journal=SimpleNamespace(event=lambda *_, **__: None),
                    close=lambda: calls.append(("close",)))
                with patch.object(fresh.time, "sleep", side_effect=AssertionError("fixed sleep")):
                    fresh.transition(app, transition, "secret")
                self.assertEqual(calls, expected + [("wait", "stopped"), ("close",)])

    def test_nonzero_process_exit_is_not_normalized_to_success(self):
        app = SimpleNamespace(
            pid=12, send=lambda *_, **__: None, wait=lambda _: None,
            process=SimpleNamespace(wait=lambda _: -6),
            journal=SimpleNamespace(event=lambda *_, **__: None), close=lambda: None)
        with self.assertRaisesRegex(AssertionError, "browser exit"):
            fresh.transition(app, "quit", "secret")

    def test_trace_uses_file_offsets_not_elf_virtual_addresses(self):
        program_headers = """LOAD 0x1000 0x2000 0x2000 0x500 0x500 R E 0x1000
LOAD 0x3000 0x6000 0x6000 0x100 0x100 RW 0x1000"""
        with patch.object(tracing.subprocess, "check_output", return_value=program_headers):
            self.assertEqual(tracing.file_offset(Path("library"), 0x2040), 0x1040)
            with self.assertRaises(ValueError):
                tracing.file_offset(Path("library"), 0x5000)

    def test_trace_symbol_lookup_does_not_pick_the_functions_lambda(self):
        binary = Path("test-library")
        symbols = ("0000000000001000 t owner::Save()\n"
                   "0000000000002000 t owner::Save()::{lambda()#1}::operator()() const\n")
        with patch.dict(tracing.SYMBOLS, {binary: symbols}, clear=True):
            self.assertEqual(tracing.symbol(binary, "owner::Save()"), (0x1000, "owner::Save()"))
            with self.assertRaises(ValueError):
                tracing.symbol(binary, "owner::Missing()")

    def test_native_trace_retains_failed_publication_result_and_order(self):
        lines = (" profileprobe-12 [001] DNZff  2.250000: profile_locked: (0xab)\n"
                 " ThreadPool-14 [002] DNZff  2.249000: publish_end: (0xab) result=4\n")
        with patch.object(Path, "read_text", return_value=lines):
            events = analysis.trace_events(Path("trace"))
        self.assertEqual([e["event"] for e in events], ["publish_end", "profile_locked"])
        self.assertEqual(events[0]["result"], 4)
        self.assertEqual(events[0]["mono_ns"], 2249000000)
        self.assertEqual(events[0]["tid"], 14)


if __name__ == "__main__":
    unittest.main()
