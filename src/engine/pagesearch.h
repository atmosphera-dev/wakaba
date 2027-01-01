// SPDX-FileCopyrightText: Copyright 2027 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

namespace wakaba {

// Looks for words in a page. They are kept nowhere else, and only until the search or the
// page ends. What shows all this is up to the window.
class PageSearch : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Belongs to a page view")
    // From begin() until end(), or until the page is gone.
    Q_PROPERTY(bool active READ isActive NOTIFY changed)
    Q_PROPERTY(QString words READ words WRITE setWords NOTIFY changed)
    // How often they are in the page, and which of these places is shown, counted from 1.
    // Both are 0 when there is none.
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    // Whether that is the answer for these words, and not one that still grows.
    Q_PROPERTY(bool finished READ isFinished NOTIFY changed)

public:
    // How the engine does it.
    struct Actions
    {
        // Whether there is a page to look in.
        std::function<bool()> isPossible;
        // Looks for these words in the page as it is now, from where the last search was.
        std::function<void(const QString &words)> find;
        // To the next place or the one before. Not while find() is still at it: for a short word
        // the engine would stay where it is, and for others it can take a wrong number.
        std::function<void(bool forward)> step;
        // Also forgets the words.
        std::function<void()> stop;
    };

    explicit PageSearch(Actions actions, QObject *parent = nullptr);

    bool isActive() const { return m_active; }
    QString words() const { return m_words; }
    void setWords(const QString &words);
    int count() const { return m_count; }
    int current() const { return m_current; }
    bool isFinished() const { return m_finished; }

    // Asks for words, also when there are some already; see begun(). False without a page.
    Q_INVOKABLE bool begin();
    // To the next place or the one before, in a circle. Without words these ask for some.
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void end();

    // Something in the page changed, so there may be more places, or fewer. That shows with the
    // next step: at once, a page that changes all the time would never keep still. Nobody tells
    // it about a frame of another site. There the numbers can be older than the page.
    void notePageChange() { m_isOutdated = true; }
    // What the engine says about the words of now.
    void found(int count, int current, bool isLast);

signals:
    void changed();
    // The kid wants to type now, in place of what is there.
    void begun();

private:
    void go(int steps);
    void find();
    void takeSteps();
    void forgetPlaces();

    const Actions m_actions;
    QString m_words;
    int m_count = 0;
    int m_current = 0;
    bool m_active = false;
    bool m_finished = false;
    bool m_isOutdated = false;
    // While the engine looks for the words, and how many steps wait for that. Back is negative.
    bool m_isSearching = false;
    int m_steps = 0;
};

} // namespace wakaba
