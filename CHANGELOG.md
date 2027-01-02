<!--
SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Changelog

What is new in Wakaba, for those who use it.

## Unreleased

- On websites the Page and Source bars shrink to colored lines. Rest the pointer
  on a line or Tab to it to see the bar. Search and Undo keep their bars open.
- Find words in the page with Ctrl+F. Enter or F3 goes on, with Shift back.
- Videos can fill the screen. A note says each time which site it is; Escape or F11 always
  ends it. F11 alone is for the whole window.

## 0.1.0 - 2027-01-02

The first release.

- The page and its HTML and CSS side by side. Point at one to find it in the other, and
  change texts, colors, numbers and styles in place.
- A button hides the line between an element and its HTML. A password profile remembers that.
- No profile, Guest and password profiles in one bar. No profile and Guest share a tile at
  its bottom: hold Alt for Guest. Password profiles are encrypted on disk, lock by
  themselves, and can be open in several windows.
- One of 50 icons, and one of eight colors for the bar and the buttons, for each profile and
  for Guest and No profile. A password profile can have a picture of your own instead.
- Change the handle or the password of a profile, or delete it with everything in it, also
  when its password is forgotten. Old copies still open with the old password.
- Site records: see what each site has stored, and forget it. Sites are forgotten by
  themselves a week after the last visit.
- Allowed and blocked sites for each password profile.
- A switch in each password profile for computers at home: names in `.home` then open with
  http right away.
- Ads and trackers are blocked, with lists that come with Wakaba.
- Tabs, several windows, and downloads that ask where to save.
- Links open in a new tab, a new window or another profile, from the page's menu and from
  other programs. Those can ask for the profiles over D-Bus.
- Wakaba's own pages say in plain words why a page can't be shown.
