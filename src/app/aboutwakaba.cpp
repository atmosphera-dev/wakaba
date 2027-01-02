// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aboutwakaba.h"

#include "commit.h"

#include <QFile>
#include <QRegularExpression>

#include <algorithm>
#include <iterator>

namespace wakaba {

using namespace Qt::StringLiterals;

namespace {

struct Part
{
    const char *name;
    const char *license;
    // One after the other.
    QStringList files;
};

// A Wakaba can be built without the lists, and then has nothing to say about them.
bool isInside(const Part &part)
{
    return QFile::exists(u":/licenses/"_s + part.files.first());
}

QList<Part> partsInside()
{
    const QList<Part> all{
            {"Wakaba", "GPL-3.0-or-later", {u"wakaba/GPL-3.0-or-later.txt"_s}},
            {"Alloy",
             "LGPL-3.0-or-later",
             {u"alloy/Alloy-LICENSE.md"_s, u"alloy/COPYING.LESSER"_s, u"alloy/COPYING"_s}},
            {"Chromium", "BSD-3-Clause", {u"alloy/Chromium-LICENSE"_s}},
            {"Chromium Embedded Framework", "BSD-3-Clause", {u"alloy/CEF-LICENSE.txt"_s}},
            {"Brave", "MPL-2.0", {u"alloy/Brave-LICENSE"_s}},
            // The first file says what was changed, the second has the license of each list.
            {"Filter lists",
             "Each list has its own",
             {u"lists/LICENSE.md"_s, u"lists/REUSE.toml"_s}},
            {"Qt", "LGPL-3.0-only", {u"alloy/COPYING.LESSER"_s, u"alloy/COPYING"_s}},
            {"DM Sans", "OFL-1.1", {u"fonts/WakabaSans-LICENSE.txt"_s}},
            {"Source Serif 4", "OFL-1.1", {u"fonts/WakabaSerif-LICENSE.txt"_s}},
            {"JetBrains Mono", "OFL-1.1", {u"fonts/WakabaMono-LICENSE.txt"_s}},
            {"Logo", "Non-commercial use only", {u"artwork/logo/LICENSE"_s}},
            {"Profile icons", "Non-commercial use only", {u"artwork/profile-icons/LICENSE"_s}},
            {"Tabler Icons", "MIT", {u"wakaba/Tabler-Icons.txt"_s}},
    };
    QList<Part> inside;
    std::ranges::copy_if(all, std::back_inserter(inside), isInside);
    return inside;
}

const QList<Part> &parts()
{
    static const QList<Part> inside = partsInside();
    return inside;
}

QVariantMap line(const QString &name, const QString &key, const QString &value)
{
    return {{u"name"_s, name}, {key, value}};
}

} // namespace

QString withoutEmptyLines(const QString &text)
{
    static const QRegularExpression aroundIt(u"\\A(\\h*\\R)+|\\s+\\z"_s);
    return QString(text).remove(aroundIt);
}

QString shownVersion(const QString &version)
{
    return version.isEmpty() ? AboutWakaba::tr("Not released yet") : version;
}

QString shownCommit(const QString &commit)
{
    if (commit.isEmpty())
        return AboutWakaba::tr("Unknown");
    return commit.endsWith(u'+') ? AboutWakaba::tr("%1, with changes").arg(commit.chopped(1))
                                 : commit;
}

QVariantList AboutWakaba::facts() const
{
    const QString value = u"value"_s;
    return {
            line(tr("Version"), value, shownVersion(QStringLiteral(WAKABA_VERSION))),
            line(tr("Commit"), value, shownCommit(QStringLiteral(WAKABA_COMMIT))),
            line(u"Alloy"_s, value, QStringLiteral(WAKABA_ALLOY_VERSION)),
            line(u"Chromium"_s, value, QStringLiteral(WAKABA_CHROMIUM_VERSION)),
            line(u"Qt"_s, value, QString::fromLatin1(qVersion())),
    };
}

QVariantList AboutWakaba::licenses() const
{
    QVariantList result;
    for (const Part &part : parts())
        result << line(QString::fromLatin1(part.name), u"license"_s,
                       QString::fromLatin1(part.license));
    return result;
}

QString AboutWakaba::licenseText(int row) const
{
    if (row < 0 || row >= parts().size())
        return {};
    QStringList texts;
    for (const QString &name : parts().at(row).files) {
        QFile file(u":/licenses/"_s + name);
        if (file.open(QIODevice::ReadOnly))
            texts << withoutEmptyLines(QString::fromUtf8(file.readAll()));
    }
    return texts.join(u"\n\n\n"_s);
}

} // namespace wakaba
