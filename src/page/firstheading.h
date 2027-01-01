// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace wakaba {

class DomTree;

// The first heading of the page as code, for example "<h1>How volcanoes form</h1>", on
// one line and without attributes. Empty when the page has none with text in it.
QString firstHeading(const DomTree &tree);

} // namespace wakaba
