# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Guest-only scoped uprobes: trace_cookie_shutdown.py <guest-workspace>.

Run as guest root. The workspace supplies sdk3/lib/libcef.so and
build/bin/profileprobe. Stop via <workspace>/run/trace.stop. This never changes
the default tracer; it refuses to reuse an existing instance/event group.
"""
import argparse
import json
import os
from pathlib import Path
import select
import signal
import subprocess

TRACE = Path("/sys/kernel/tracing")
GROUP = "wakaba_a031_cookie"
INSTANCE = TRACE / "instances" / GROUP
SYMBOLS = {}


def file_offset(binary, address):
    headers = subprocess.check_output(["readelf", "-lW", str(binary)], text=True)
    for line in headers.splitlines():
        fields = line.split()
        if fields and fields[0] == "LOAD":
            offset, virtual, _, size = map(lambda value: int(value, 16), fields[1:5])
            if virtual <= address < virtual + size:
                return address - virtual + offset
    raise ValueError(f"no file-backed segment for {address:x}")


def symbol(binary, fragment):
    if binary not in SYMBOLS:
        SYMBOLS[binary] = subprocess.check_output(["nm", "-anC", str(binary)], text=True)
    output = SYMBOLS[binary]
    found = []
    for line in output.splitlines():
        pieces = line.split(" ", 2)
        if len(pieces) == 3 and pieces[2].startswith(fragment) and "::{lambda" not in pieces[2]:
            found.append((int(pieces[0], 16), pieces[2]))
    if len(found) != 1:
        raise ValueError((fragment, found))
    return found[0]


def put(path, value):
    path.write_text(value + "\n")


def event_command(command):
    # tracefs is a command interface, not a seekable append-only text file.
    fd = os.open(TRACE / "uprobe_events", os.O_WRONLY)
    try:
        os.write(fd, (command + "\n").encode())
    finally:
        os.close(fd)


def definitions(root):
    sdk = (root / "sdk3/lib/libcef.so").resolve()
    probe = root / "build/bin/profileprobe"
    return [
        ("p", "cookie_add", sdk, "alloy::site_records::RecordCookieStore::Jar::Add(", ""),
        ("p", "cookie_opened", sdk, "alloy::site_records::RecordCookieStore::Jar::OnOpened(",
         "result=%cx:s32"),
        ("p", "cookie_save", sdk, "alloy::site_records::RecordCookieStore::Jar::Save()", ""),
        ("p", "cookie_saved", sdk, "alloy::site_records::RecordCookieStore::Jar::OnSaved(",
         "result=%cx:s32"),
        ("p", "cookie_flush", sdk, "alloy::site_records::RecordCookieStore::Jar::FlushThen(", ""),
        ("p", "cookie_disconnect", sdk,
         "alloy::site_records::RecordCookieStore::Jar::OnDisconnected()", ""),
        ("p", "cookie_drained", sdk, "alloy::site_records::RecordCookieStore::Jar::OnDrained()", ""),
        ("p", "publish_begin", sdk, "alloy::site_records::RecordStores::Publish()", ""),
        ("r", "publish_end", sdk, "alloy::site_records::RecordStores::Publish()", "result=$retval:s32"),
        ("p", "commit_begin", sdk, "net::SQLitePersistentCookieStore::Backend::DoCommit()", ""),
        ("r", "commit_end", sdk, "net::SQLitePersistentCookieStore::Backend::DoCommit()", ""),
        ("p", "stores_close", sdk, "alloy::site_records::RecordStores::CloseAll(", ""),
        ("p", "stores_give_up", sdk, "alloy::site_records::RecordStores::GiveUp(", ""),
        ("p", "files_lock", sdk, "alloy::site_records::RecordFileSystem::Lock()", ""),
        ("p", "wipe_keys", sdk, "(anonymous namespace)::ProfileRuntime::WipeKeys(", ""),
        ("p", "network_add", sdk, "network::AlloyCookieClient::AddCookie(", ""),
        ("p", "network_send", sdk, "network::AlloyCookieClient::Send()", ""),
        ("p", "network_flush", sdk, "network::AlloyCookieClient::Flush(", ""),
        ("p", "lock_asked", probe, "wakaba::EncryptedProfile::tryLock()", ""),
        ("p", "lock_reply", probe, "wakaba::EncryptedProfile::finishTry(", "result=%si:s32"),
        ("p", "profile_locked", probe, "wakaba::EncryptedProfile::finishLocking()", ""),
        ("p", "profile_opening", probe, "wakaba::EncryptedProfile::startOpening(", ""),
        ("p", "engine_stop", probe, "wakaba::Engine::stop()", ""),
    ]


def main(root):
    root = root.resolve()
    os.environ["TMPDIR"] = str(root / "tmp")
    assert os.geteuid() == 0
    assert not INSTANCE.exists(), "do not reuse another trace instance"
    assert not any(GROUP + "/" in line for line in (TRACE / "uprobe_events").read_text().splitlines())
    stop = False

    def finish(*_):
        nonlocal stop
        stop = True

    signal.signal(signal.SIGTERM, finish)
    signal.signal(signal.SIGINT, finish)
    events = []
    manifest = []
    fd = None
    try:
        INSTANCE.mkdir()
        put(INSTANCE / "tracing_on", "0")
        put(INSTANCE / "trace_clock", "mono")
        put(INSTANCE / "buffer_size_kb", "256")
        for kind, event, binary, fragment, arguments in definitions(root):
            address, name = symbol(binary, fragment)
            offset = file_offset(binary, address)
            definition = f"{kind}:{GROUP}/{event} {binary}:0x{offset:x} {arguments}".rstrip()
            event_command(definition)
            events.append(event)
            manifest.append(dict(event=event, symbol=name, address=hex(address),
                                 offset=hex(offset), definition=definition))
        put(INSTANCE / "events" / GROUP / "enable", "1")
        fd = os.open(INSTANCE / "trace_pipe", os.O_RDONLY | os.O_NONBLOCK)
        put(INSTANCE / "tracing_on", "1")
        (root / "logs/cookie-trace-symbols.json").write_text(json.dumps(manifest, indent=2))
        (root / "run/trace.ready").write_text(str(os.getpid()))
        with (root / "logs/cookie-trace.txt").open("wb", buffering=0) as output:
            while not stop and not (root / "run/trace.stop").exists():
                if select.select([fd], [], [], 0.2)[0]:
                    try:
                        output.write(os.read(fd, 65536))
                    except BlockingIOError:
                        pass
            put(INSTANCE / "tracing_on", "0")
            while True:
                try:
                    chunk = os.read(fd, 65536)
                except BlockingIOError:
                    break
                if not chunk:
                    break
                output.write(chunk)
        stats = {str(path.relative_to(INSTANCE)): path.read_text()
                 for path in (INSTANCE / "per_cpu").glob("cpu*/stats")}
        (root / "logs/cookie-trace-stats.json").write_text(json.dumps(stats, indent=2))
    finally:
        if fd is not None:
            os.close(fd)
        if INSTANCE.exists():
            put(INSTANCE / "tracing_on", "0")
            if (INSTANCE / "events" / GROUP / "enable").exists():
                put(INSTANCE / "events" / GROUP / "enable", "0")
            INSTANCE.rmdir()
        for event in reversed(events):
            event_command(f"-:{GROUP}/{event}")
        (root / "run/trace.removed").write_text(json.dumps(dict(
            instance_absent=not INSTANCE.exists(),
            events_absent=GROUP not in (TRACE / "uprobe_events").read_text())))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("workspace", type=Path)
    main(parser.parse_args().workspace)
