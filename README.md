<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Wakaba

A privacy focused browser: the page on the left, its live editable source on the
right.

![Wakaba with a page about volcanoes on the left and its HTML on the right. The mouse is on the heading "How volcanoes form". It has a frame, and a line leads from it to its h1 element in the HTML, which is marked in green. Below the HTML is the CSS of the heading: its size, color and margin.](docs/images/wakaba.webp)

Point at something on the page, and its HTML lights up beside it, with a line from
one to the other. Point at the HTML, and the page shows what it makes. Click a word, a
color or a number in the source and change it: the page follows at once. It is only
your copy, so nothing can break. Reload brings the original back.

Wakaba is made for learning how the web and browsers work, and that includes what a
browser remembers about you. You decide that, by choosing a profile.

## Profiles

The bar on the left has your password profiles, and at its bottom one tile for
No profile. Hold Alt and click the tile to open Guest. In a Guest window it is the other
way around.

| Profile | What Wakaba keeps about the sites you visit |
|---|---|
| No profile | Only the addresses for Back and Forward, until you close the tab. Sites can't store data, so some don't work here |
| Guest | What sites store, in memory only, until you close the window |
| Password profiles, as many as you like | On disk, encrypted with your password. A site is forgotten a week after your last visit |

A password profile locks when you close Wakaba, when the computer sleeps or its screen
locks, and after 15 minutes without use. You can change the last two. Its handle and its
picture can be seen even when it is locked.

**If you forget its password, nobody can open it, and nobody can reset it.** You can
still delete it. To change the password, you need the current one.

An old copy of a profile still opens with its old password. If somebody knows that password
and may have a copy, make a new profile: changing the password doesn't change the key inside.

In the settings of a password profile you can change its handle and its password, and list
sites: allow only some, for example for school, or block some. In its Site records you see
each site that is remembered, and can forget it with everything it has stored.

Every profile can have its own icon and its own color for the bar and the buttons, and so
can Guest and No profile. A password profile can also have a picture of your own.

## Privacy

- Wakaba blocks ads and trackers with [the lists it comes with](https://github.com/atmosphera-dev/wakaba-lists),
  and tells you if they are missing or damaged.
- It tries HTTPS first, and HTTP only if a site doesn't answer there. Numbers like
  `192.168.1.1`, single names like `router` and `localhost` are tried with HTTP first. In a
  password profile, names in `.home` can open with HTTP right away.
- A site can open another tab only when you click.
- Sites get no camera, microphone or location, and can't send notifications.
- There is no search engine and no suggestions: what you type in the address row goes
  to nobody but the site you name.
- There is no Wakaba account.

## What it can't do yet

- It runs on Linux on 64-bit Intel and AMD processors only.
- Games and maps that need WebGL don't work, and neither do films with copy protection.
- There are no bookmarks, no search in a page, no page zoom, no full screen and no printing.
- Your tabs don't come back after a restart.
- It doesn't open pages that are files on your computer.
- It doesn't show PDF files. You can save them.
- New lists against ads and trackers come only with a new Wakaba.

## Report a fault

Please tell us about a fault in the [issues](https://github.com/atmosphera-dev/wakaba/issues).
For a security problem, write to us in private with
[a security report](https://github.com/atmosphera-dev/wakaba/security/advisories/new).

## Install or build it

[INSTALL.md](INSTALL.md) says how to install Wakaba from a package or from source, how
to update it, and where your data is. To work on Wakaba itself, see
[docs/building.md](docs/building.md). Programs that open links can offer your profiles:
[docs/dbus.md](docs/dbus.md). What is new is in [CHANGELOG.md](CHANGELOG.md).

Wakaba is made with [Qt](https://www.qt.io) and
[Alloy](https://github.com/atmosphera-dev/alloy), an engine from Chromium and Brave.
[Gumbo](https://codeberg.org/gumbo-parser/gumbo-parser) finds the places in the text of a page.

## License

The program is free software under the GNU General Public License, version 3 or later:
see [LICENSE](LICENSE). Some parts have terms of their own:

| Part | Terms |
|---|---|
| **The 50 profile icons**, `assets/profile-icons` | **Non-commercial use only**: [LICENSE](assets/profile-icons/LICENSE). Generated with Qwen-Image-2.1-Turbo |
| **The logo and the desktop icons**, `assets/logo` | **Non-commercial use only**: [LICENSE](assets/logo/LICENSE). Made with Ideogram-4.6-dev, refined with Qwen-Image-2.1-Turbo |
| The fonts, `src/ui/fonts` | SIL Open Font License; the notices are beside them. Made from DM Sans, Source Serif 4 and JetBrains Mono with `tools/make_fonts.py` |
| The small icons, from [Tabler Icons](https://github.com/tabler/tabler-icons) 3.34.1 | [MIT](LICENSES/Tabler-Icons.txt) |
| InterActive, `src/thirdparty/interactive` | LGPL-3.0-or-later; see the README there |

A package also has Alloy and the filter lists in it, with their own licenses. One of the
lists, the Polish one, is for non-commercial use only.

For any commercial use, replace the profile icons and the logo with others, also in the
picture at the top, `docs/images/wakaba.webp`, and look at the
[licenses of the lists](https://github.com/atmosphera-dev/wakaba-lists#licenses).
