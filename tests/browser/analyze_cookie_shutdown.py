# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Guest-only join of CLOCK_MONOTONIC harness events and the private SDK trace."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re


def trace_events(path):
    found = []
    for line in path.read_text().splitlines():
        match = re.search(r"\s(\d+\.\d+): (\w+):", line)
        if not match:
            continue
        status = re.search(r"\bresult=(-?\d+)", line)
        tid = re.search(r"-(\d+)\s+\[", line)
        found.append(dict(mono_ns=round(float(match[1]) * 1e9), event=match[2],
                          tid=int(tid[1]) if tid else None,
                          **({"result": int(status[1])} if status else {})))
    return sorted(found, key=lambda item: item["mono_ns"])


def analyze(root, trace):
    results = [json.loads(line) for line in (root / "logs/results.jsonl").read_text().splitlines()]
    joined = []
    for result in results:
        journal = [json.loads(line) for line in
                   (root / "logs/cases" / f"{result['value']}.jsonl").read_text().splitlines()]
        start = journal[0]["mono_ns"]
        ended = next((e for e in journal if e["event"] == "process_end"), journal[-1])
        end = ended["mono_ns"]
        native = [e for e in trace if start <= e["mono_ns"] <= end]
        events = [e for e in journal if start <= e["mono_ns"] <= end] + native
        events.sort(key=lambda e: e["mono_ns"])
        seen = next((e for e in events if e["event"] == "page_seen"), None)
        change = [e for e in native if e["event"] == "cookie_add"]
        result["native_events"] = dict(Counter(e["event"] for e in native))
        result["native_errors"] = [e for e in native if e.get("result", 0) != 0
                                   and not (e["event"] == "cookie_opened"
                                            and e["result"] == 1)]
        result["store_deadline"] = any(e["event"] == "stores_give_up" for e in native)
        result["lock_replies"] = [e["result"] for e in native if e["event"] == "lock_reply"]
        result["published"] = [e for e in native if e["event"] == "publish_end"]
        if seen and change:
            result["cookie_add_to_seen_ms"] = (seen["mono_ns"] - change[-1]["mono_ns"]) / 1e6
        if seen and result["loaded"] and result.get("load"):
            result["load_covers_confirmation"] = all(
                worker["start_ns"] <= seen["mono_ns"] <= worker["end_ns"]
                for worker in result["load"])
        joined.append(dict(result=result, ordered_events=events))
    cells = Counter((r["method"], r["transition"], r["delay_ms"], r["loaded"])
                    for r in results)
    summary = dict(
        completed=len(results), passed=sum(r["ok"] for r in results),
        failed=sum(not r["ok"] for r in results),
        setup_errors=sum("error" in r for r in results),
        deliberate_load=sum(r["loaded"] for r in results),
        cells=[dict(method=m, transition=t, delay_ms=d, loaded=loaded, count=count,
                    failed=sum(not r["ok"] for r in results if
                               (r["method"], r["transition"], r["delay_ms"], r["loaded"])
                               == (m, t, d, loaded)))
               for (m, t, d, loaded), count in sorted(cells.items())],
        losses=[row["result"] for row in joined if not row["result"]["ok"]],
        trace_missing_add=[row["result"]["number"] for row in joined
                           if not row["result"]["native_events"].get("cookie_add")],
        trace_missing_lock=[row["result"]["number"] for row in joined
                            if not row["result"]["native_events"].get("profile_locked")],
        load_not_covering_confirmation=[row["result"]["number"] for row in joined
                                       if row["result"].get("load_covers_confirmation") is False])
    output = root / "analysis"
    output.mkdir(exist_ok=True)
    with (output / "joined.jsonl").open("w") as file:
        for row in joined:
            file.write(json.dumps(row) + "\n")
    (output / "summary.json").write_text(json.dumps(summary, indent=2))
    print(json.dumps({k: v for k, v in summary.items() if k not in ("losses", "cells")}, indent=2))
    print("failures by method/transition/load:")
    print(json.dumps(sorted(Counter((r["method"], r["transition"], r["loaded"])
                                    for r in results if not r["ok"]).items()), indent=2))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("root", type=Path)
    parser.add_argument("trace", type=Path)
    options = parser.parse_args()
    analyze(options.root, trace_events(options.trace))


if __name__ == "__main__":
    main()
