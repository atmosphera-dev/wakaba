// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "filerequest.h"

#include <QTest>

using namespace wakaba;
using namespace Qt::StringLiterals;
using Kind = FileRequest::Kind;

class TestFileRequest : public QObject
{
    Q_OBJECT

private:
    QList<QStringList> m_answers;

    FileRequest::Answer answer()
    {
        return [this](const QStringList &paths) { m_answers << paths; };
    }

private slots:
    void init() { m_answers.clear(); }

    void patterns()
    {
        QCOMPARE(namePatterns({u".png;.jpg"_s, u".jpg"_s}),
                 QStringList({u"*.png"_s, u"*.PNG"_s, u"*.jpg"_s, u"*.JPG"_s}));
        QCOMPARE(namePatterns({u".tar.gz"_s}), QStringList({u"*.tar.gz"_s, u"*.TAR.GZ"_s}));
        // These would change what the list means.
        QCOMPARE(namePatterns({u".a)b;.x y;.*;png;.;"_s, QString()}), QStringList());
    }

    void chosen()
    {
        const QList<QUrl> files{QUrl(u"file:///tmp/a%20b.png"_s), QUrl(u"file:///tmp/c.png"_s),
                                QUrl(u"https://example.org/d.png"_s)};
        FileRequest request;
        request.ask(Kind::Files, {u"*.png"_s}, answer());
        QCOMPARE(request.kind(), Kind::Files);
        QCOMPARE(request.patterns(), QStringList(u"*.png"_s));
        request.choose(files);
        QCOMPARE(request.kind(), Kind::None);
        QCOMPARE(m_answers.last(), QStringList({u"/tmp/a b.png"_s, u"/tmp/c.png"_s}));

        request.ask(Kind::File, {}, answer());
        request.choose(files);
        QCOMPARE(m_answers.last(), QStringList(u"/tmp/a b.png"_s));
        request.choose(files);
        QCOMPARE(m_answers.size(), 2);
    }

    void cancelled()
    {
        {
            FileRequest request;
            request.ask(Kind::File, {}, answer());
            request.cancel();
            request.cancel();
            QCOMPARE(m_answers.size(), 1);
            // The next one ends the last one.
            request.ask(Kind::File, {}, answer());
            request.ask(Kind::Files, {}, answer());
            QCOMPARE(m_answers.size(), 2);
        }
        QCOMPARE(m_answers, QList<QStringList>(3));
    }
};

QTEST_GUILESS_MAIN(TestFileRequest)
#include "tst_filerequest.moc"
