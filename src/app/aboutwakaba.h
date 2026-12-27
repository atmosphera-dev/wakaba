// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// What this Wakaba is and what it is made of, for AboutCard.
class AboutWakaba : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Maps with name and value.
    Q_PROPERTY(QVariantList facts READ facts CONSTANT)
    // Maps with name and license.
    Q_PROPERTY(QVariantList licenses READ licenses CONSTANT)

public:
    using QObject::QObject;

    QVariantList facts() const;
    QVariantList licenses() const;
    // The whole text of the license in this row. Empty when there is no such row.
    Q_INVOKABLE QString licenseText(int row) const;
};

// How the version and the commit are shown. Both can be unknown, and a + after the commit
// means that something was changed since.
QString shownVersion(const QString &version);
QString shownCommit(const QString &commit);

// The text without the empty lines before and after it. The first line keeps its place.
QString withoutEmptyLines(const QString &text);

} // namespace wakaba
