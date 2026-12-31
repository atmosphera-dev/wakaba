#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
# SPDX-License-Identifier: GPL-3.0-or-later
"""Real Alloy system events over an owned bus; never suspend or lock the desktop."""
import contextlib
import os
from pathlib import Path
import select
import shutil
import subprocess
import sys
import tempfile


def serve():
    """The same provider surfaces as Alloy's autolock_service.py consumer fixture."""
    import dbus
    import dbus.mainloop.glib
    import dbus.service
    from gi.repository import GLib

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    names = [dbus.service.BusName(name, bus) for name in (
        'org.freedesktop.login1', 'org.alloy.AutoLockFixture')]
    manager_interface = 'org.freedesktop.login1.Manager'
    session_interface = 'org.freedesktop.login1.Session'
    own = '/org/freedesktop/login1/session/own'

    class Manager(dbus.service.Object):
        @dbus.service.method(manager_interface, in_signature='u', out_signature='o')
        def GetSessionByPID(self, pid):
            print('SESSION_BY_PID', int(pid), flush=True)
            return dbus.ObjectPath(own)

        @dbus.service.method('org.freedesktop.DBus.Properties',
                             in_signature='ss', out_signature='v')
        def Get(self, interface, name):
            assert interface == manager_interface and name == 'PreparingForSleep'
            return dbus.Boolean(False)

        @dbus.service.signal(manager_interface, signature='b')
        def PrepareForSleep(self, preparing):
            pass

    class Session(dbus.service.Object):
        @dbus.service.method('org.freedesktop.DBus.Properties',
                             in_signature='s', out_signature='a{sv}')
        def GetAll(self, interface):
            assert interface == session_interface
            return {'Active': dbus.Boolean(True), 'LockedHint': dbus.Boolean(False)}

        @dbus.service.signal('org.freedesktop.DBus.Properties', signature='sa{sv}as')
        def PropertiesChanged(self, interface, changed, invalidated):
            pass

        @dbus.service.signal(session_interface, signature='')
        def Lock(self):
            pass

    manager = Manager(bus, '/org/freedesktop/login1')
    session = Session(bus, own)

    class Control(dbus.service.Object):
        @dbus.service.method('org.alloy.AutoLockFixture', in_signature='s', out_signature='')
        def Trigger(self, trigger):
            print('TRIGGER', trigger, flush=True)
            if trigger == 'sleep':
                manager.PrepareForSleep(True)
            elif trigger == 'logind-lock':
                session.Lock()
            elif trigger == 'switch':
                session.PropertiesChanged(session_interface, {'Active': dbus.Boolean(False)}, [])
            else:
                raise ValueError(trigger)

    control = Control(bus, '/org/alloy/Test')
    print('READY_PRIVATE_LOGIND', flush=True)
    GLib.MainLoop().run()
    # Keep registered objects and names for the loop's lifetime.
    return names, manager, session, control


def ready_line(process):
    """Bound a fixture startup wait, not the speed of the product."""
    if not select.select([process.stdout], [], [], 30)[0]:
        raise RuntimeError('private bus fixture did not start')
    return process.stdout.readline().decode().strip()


def missing():
    """What isn't there for the private bus, or nothing."""
    for name in ('dbus-daemon', 'dbus-send', 'Xvfb'):
        if not shutil.which(name):
            return name
    check = subprocess.run([sys.executable, '-c', 'import dbus; from gi.repository import GLib'])
    return 'python dbus and gi' if check.returncode else None


@contextlib.contextmanager
def private_logind():
    """A system bus of our own with a login service on it. Gives the environment for it."""
    with tempfile.TemporaryDirectory(prefix='systemlocks-', dir=os.environ['TMPDIR']) as folder:
        env = dict(os.environ)
        address = 'unix:path=' + str(Path(folder) / 'system.bus')
        bus = subprocess.Popen(
            ['dbus-daemon', '--session', '--nofork', '--address=' + address, '--print-address=1'],
            stdout=subprocess.PIPE, env=env)
        fixture = None
        try:
            assert ready_line(bus).split(',')[0] == address
            env.update(DBUS_SYSTEM_BUS_ADDRESS=address, DBUS_SESSION_BUS_ADDRESS=address,
                       WAKABA_PRIVATE_LOGIND='1')
            fixture = subprocess.Popen([sys.executable, '-B', __file__, '--service'],
                                       env=env, stdout=subprocess.PIPE)
            assert ready_line(fixture) == 'READY_PRIVATE_LOGIND'
            yield env
        finally:
            for process in (fixture, bus):
                if process is not None:
                    process.terminate()
                    process.wait(timeout=30)
                    # What it said, too.
                    print(process.stdout.read().decode(), end='')
                    process.stdout.close()


def trigger(env, what):
    """Has the login service say this; see Control."""
    subprocess.run(['dbus-send', '--system', '--type=method_call', '--print-reply',
                    '--dest=org.alloy.AutoLockFixture', '/org/alloy/Test',
                    'org.alloy.AutoLockFixture.Trigger', 'string:' + what],
                   env=env, check=True, stdout=subprocess.DEVNULL)


def run(program, cases=None):
    if name := missing():
        print(f'Skipped: needs {name}')
        return 77
    with private_logind() as env:
        result = subprocess.run(
            [sys.executable, '-B', str(Path(__file__).with_name('on_xserver.py')), program,
             *(cases or ['nativeSystemLocksRespectTheProfileChoice',
                         'systemEventDuringOpeningShowsItsReason'])], env=env)
        return result.returncode


if __name__ == '__main__':
    if sys.argv[1] == '--service':
        serve()
    else:
        sys.exit(run(sys.argv[1], sys.argv[2:]))
