<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Wakaba on D-Bus

For programs that choose where a link opens. They can show each place of Wakaba, "No profile",
"Guest" and every password profile, as a target of its own.

| What | Value |
|---|---|
| Bus | The user's session bus |
| Name | `app.atmosphera.Wakaba` |
| Path | `/app/atmosphera/Wakaba` |
| Interface | `app.atmosphera.Wakaba1` |

Call it whether Wakaba runs or not. If it doesn't, the bus starts a small helper that answers and
ends by itself. Only `Open` starts the browser. The number at the end of the interface changes when
something changes that a caller has to know; new options can come without that.

## Members

**`ListPlaces() -> a(sss)`**: id, kind and name of each place: first "No profile" and "Guest", then
the profiles in the order of Wakaba's bar.

- The id is `none`, `guest`, or a text of its own for each profile. It stays the same when the
  profile is renamed. Keep the id, not the name.
- The kind is `none`, `guest` or `profile`. There may be more some day; leave out what you don't
  know.
- The name is what Wakaba shows, in the user's language for the first two.

**`Picture(s id, i size) -> ay`**: the picture of a place, as a square PNG of `size` pixels, 256 at
most. Wakaba shows it with round corners; the PNG has none.

**`Open(s id, s address, a{sv} options)`**: opens the address there. The answer comes when Wakaba
has the address. If Wakaba doesn't run, it is started first. On the error `CannotStart`, start
`wakaba --place ID ADDRESS` yourself.

- A locked profile shows the page to unlock it, and the address opens after that. If the user goes
  to another place instead, the address is forgotten.
- What is no web address opens a page that says so.
- An empty address only shows the place.

| Option | Type | Meaning |
|---|---|---|
| `activation-token` | `s` | From `xdg_activation_v1`, so that the window may come to the front |
| `new-window` | `b` | In a window of its own |

Options that Wakaba doesn't know are ignored.

**`PlacesChanged()`**: a signal. Ask for the list and the pictures again. It only comes while Wakaba
runs. Nothing changes while it doesn't.

## Errors

| Error | When |
|---|---|
| `app.atmosphera.Wakaba1.Error.UnknownPlace` | There is no place with this id, perhaps not any more. Nothing was opened, and nothing opens in another place instead |
| `app.atmosphera.Wakaba1.Error.CannotStart` | Wakaba doesn't run and couldn't be started from the bus, for example because the bus knows neither `WAYLAND_DISPLAY` nor `DISPLAY`. Nothing was opened, and nothing opens later. A program with a window of its own knows the screen: it can start `wakaba --place ID ADDRESS` |
| `org.freedesktop.DBus.Error.InvalidArgs` | The size isn't more than 0, the address is longer than 128 KiB, or the activation token is longer than 1 KiB. Nothing was opened |

## Try it

```sh
busctl --user call app.atmosphera.Wakaba /app/atmosphera/Wakaba app.atmosphera.Wakaba1 ListPlaces
busctl --user call app.atmosphera.Wakaba /app/atmosphera/Wakaba app.atmosphera.Wakaba1 \
    Open 'ssa{sv}' guest https://example.org 0
```

## Without D-Bus

`wakaba --place ID [--new-window] ADDRESS` does the same. If there is no such place, a small window
says so. For a moment every user of the computer can read the id and the address then; see below.

## What others can learn

Every program that runs as the same user can read the names and the pictures of the profiles here.
Wakaba's bar shows both without a password, too. Nothing else is on the bus: not which profile is
unlocked or open, no tabs, no addresses, no list of sites, and no folder.

An address given to `Open` passes over the user's own bus. If Wakaba has to be started for it, it
gets the address and the id of the place in a way that only the two programs can see. They are in no
command line.

A program that starts `wakaba` with an address itself puts it, and the id, in the command line of
the new process. Every user of the computer can read that for a moment, until Wakaba overwrites it
as the first thing it does. Wakaba writes neither to a file or a log.

## Installing

The bus finds the helper through `packages/app.atmosphera.Wakaba.service`. It belongs into
`/usr/local/share/dbus-1/services/`, and its `Exec` line names the installed program.

A Wakaba that the bus starts gets the bus's environment. The desktop has to name the screen there:
`WAYLAND_DISPLAY` for the window, and `DISPLAY` for copying to and from other programs.
