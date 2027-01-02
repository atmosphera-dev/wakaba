<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Installing Wakaba

For Linux on a 64-bit Intel or AMD processor. Get Wakaba [from a package](#from-a-package)
or [from source](#from-source), then [put it in place](#put-it-in-place). Updating goes
the same way; see [Update](#update) first.

**For non-commercial use only:** the 50 profile icons and the logo may not be used for
anything else. Their terms are in `assets/profile-icons/LICENSE` and `assets/logo/LICENSE`,
and in a package under `share/licenses/wakaba/`.

Use one terminal for all steps, because some commands use what an earlier one has set. Run
Wakaba as yourself, never as root.

## What it needs

A Wayland desktop, or one with an X server, and Qt 6.8 or newer. A package needs more: at
least the Qt and the C library (glibc) it was built with, which the release names. With older
ones it can be installed, but doesn't start. So on Debian 13, build Wakaba from source.

Arch Linux, up to date:

```sh
sudo pacman -S --needed zstd qt6-base qt6-declarative qt6-svg qt6-imageformats \
  qt6-wayland glib2 libxcb nss alsa-lib at-spi2-core libcups libxcomposite libxdamage \
  libxrandr libxkbcommon mesa pango gumbo-parser ttf-liberation
```

On Debian 13, `packages/debian-13.txt` in the source lists the packages.

Where a page shows boxes instead of letters, a font for that language is missing. On Arch
Linux, `noto-fonts` and `noto-fonts-cjk` have most of them.

On Wayland, copying to and from other programs also needs Xwayland. Most desktops start it
by themselves; niri needs `xwayland-satellite`.

## From a package

Packages are on the [releases page](https://github.com/atmosphera-dev/wakaba/releases).
Download the file that ends in `linux-x64.tar.zst` and the one beside it that ends in
`.sha256`. In the folder with both, with the name of your file without `.tar.zst`:

```sh
NAME=wakaba-<version>-linux-x64
sha256sum -c "$NAME.tar.zst.sha256"
```

Go on only if it says `OK`.

```sh
sudo mkdir -p /opt/wakaba
sudo tar --zstd --no-same-owner -xf "$NAME.tar.zst" -C /opt/wakaba
```

Then [put it in place](#put-it-in-place).

## From source

Get the source with `git`, which `sudo pacman -S --needed git` or `sudo apt-get install git`
installs if it is missing, and go into its folder:

```sh
git clone https://github.com/atmosphera-dev/wakaba.git
cd wakaba
```

That is the newest state, also with what isn't released yet. For a release, go to its tag.
`git tag` lists them:

```sh
git checkout <tag>
```

What the build needs on Arch Linux, besides the packages above:

```sh
sudo pacman -S --needed base-devel cmake ninja git python wayland wayland-protocols
```

On Debian 13, with what Wakaba needs to run:

```sh
sudo apt-get install $(grep -v '^#' packages/debian-13.txt) \
  g++ cmake ninja-build pkg-config git zstd python3 ca-certificates \
  qt6-base-dev qt6-declarative-dev libglib2.0-dev libxcb1-dev libxcb-res0-dev \
  libxcb-xfixes0-dev libwayland-dev libwayland-bin wayland-protocols libgumbo-dev
```

Get the engine and the lists against ads and trackers. Both are checked against `pins.json`.
The folder may be writable only for you, which Debian doesn't do by itself:

```sh
chmod go-w .
tools/fetch_deps.py
```

The command prints two lines, `ALLOY_SDK_DIR=...` and `WAKABA_LISTS_DIR=...`. Put their
values in here:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  '-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG' \
  -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON '-DCMAKE_INSTALL_RPATH=$ORIGIN' \
  -DALLOY_SDK_DIR=<value> -DWAKABA_LISTS_DIR=<value>
cmake --build build
```

Leave `-O2` as it is: with `-O3`, GCC 16 stops at a false warning.

Copy what was built to a folder of its own, with everything it needs:

```sh
NAME=wakaba-source-$(date +%Y%m%d-%H%M)
sudo mkdir -p "/opt/wakaba/$NAME/share/icons" "/opt/wakaba/$NAME/share/applications" \
  "/opt/wakaba/$NAME/share/dbus-1/services"
sudo cp -rL build/bin "/opt/wakaba/$NAME/"
sudo cp -r assets/logo/hicolor "/opt/wakaba/$NAME/share/icons/"
sudo cp packages/app.atmosphera.Wakaba.service "/opt/wakaba/$NAME/share/dbus-1/services/"
sudo cp packages/wakaba.desktop "/opt/wakaba/$NAME/share/applications/"
```

## Put it in place

The same for a package and for source:

```sh
sudo chown -R root:root "/opt/wakaba/$NAME"
sudo chmod -R a+rX,go-w "/opt/wakaba/$NAME"
sudo ln -sfn "/opt/wakaba/$NAME" /opt/wakaba/current
sudo mkdir -p /usr/local/bin /usr/local/share/icons
sudo ln -sfn /opt/wakaba/current/bin/wakaba /usr/local/bin/wakaba
sudo cp -r --no-preserve=ownership /opt/wakaba/current/share/icons/hicolor /usr/local/share/icons/
sudo install -Dm644 /opt/wakaba/current/share/applications/wakaba.desktop \
  /usr/local/share/applications/wakaba.desktop
sudo install -Dm644 /opt/wakaba/current/share/dbus-1/services/app.atmosphera.Wakaba.service \
  /usr/local/share/dbus-1/services/app.atmosphera.Wakaba.service
busctl --user call org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus ReloadConfig
```

With the last two commands, other programs can offer your profiles for a link; see
[docs/dbus.md](docs/dbus.md). The very last one prints nothing if all is well.

Keep the whole folder together: Wakaba needs what is beside it in `bin`.

## Check

```sh
ldd /opt/wakaba/current/bin/wakaba /opt/wakaba/current/bin/libcef.so | grep 'not found'
busctl --user call app.atmosphera.Wakaba /app/atmosphera/Wakaba app.atmosphera.Wakaba1 ListPlaces
```

The first one prints nothing. The second one names "No profile", "Guest" and your profiles,
without opening a window.

Now start Wakaba from your desktop's menu, or with `wakaba wikipedia.org`. If a line in the
window says that it can't block ads and trackers, the lists are missing or damaged: install
it again.

## Update

1. Close Wakaba with Ctrl+Q, and wait until `pgrep -x wakaba` prints nothing.
2. If you have password profiles and want to be able to go back, copy them:
   `cp -a ~/.local/share/wakaba ~/wakaba-copy`.
   We don't promise that an older Wakaba can read what a newer one has written.
3. Follow [from a package](#from-a-package) or [from source](#from-source) again. For source,
   use the folder you have instead of `git clone`: run `git fetch --tags` there and go to the
   tag of the new release, or run `git checkout master` and `git pull` for the newest state.
   The rest as it stands.
4. [Put it in place](#put-it-in-place) and [check](#check) it.

Your profiles stay as they are. The earlier version stays in `/opt/wakaba`, too. To go back to
it, close Wakaba and point to its folder:

```sh
ls /opt/wakaba
sudo ln -sfn /opt/wakaba/<earlier folder> /opt/wakaba/current
```

When you don't need it any more, delete it with `sudo rm -r /opt/wakaba/<earlier folder>`.

## Where your data is

| What | Where |
|---|---|
| Your profiles, encrypted, with their names and pictures, which are not | `~/.local/share/wakaba` |
| Files you save | Where you choose |

The folder is there as soon as you make the first password profile. Nobody can open a copy
of a profile without its password either.

To change a password: open the profile, then "Settings" and "Change password". A copy from
before, as in [Update](#update), still opens with the old password, and has the same key as the
profile now. So if somebody knows the old password and may have a copy, make a new profile and
delete this one.

## Remove

Close Wakaba first.

```sh
sudo rm -r /opt/wakaba
sudo rm /usr/local/bin/wakaba /usr/local/share/applications/wakaba.desktop \
  /usr/local/share/dbus-1/services/app.atmosphera.Wakaba.service \
  /usr/local/share/icons/hicolor/*/apps/wakaba.*
```

Your profiles are still there after that. A finished download that couldn't be saved may still
be in Wakaba's cache, as a hidden file. This shows it, so that you can move it out:
`find ~/.cache/wakaba -name .download.part`.

**This deletes your profiles and Wakaba's cache for good:**
`rm -rf ~/.local/share/wakaba ~/.cache/wakaba`.
