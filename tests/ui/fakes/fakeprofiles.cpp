// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fakeprofiles.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace wakaba {

void RememberingBackend::create(const QString &folder, Password password, Answer answer)
{
    received << password.text().toString();
    const bool ok = !refusesToCreate && QDir().mkpath(folder);
    if (ok)
        passwords[folder] = received.last();
    answerLater(answer, ok);
}

void RememberingBackend::unlock(const QString &folder, Password password, Answer answer)
{
    received << password.text().toString();
    answerLater(answer, passwords.value(folder) == received.last());
}

void RememberingBackend::lock(const QString &, Answer answer)
{
    answerLater(answer, !failsToLock);
}

void RememberingBackend::remove(const QString &folder, Answer answer)
{
    answerLater(answer, !failsToRemove && QDir(folder).removeRecursively());
}

void RememberingBackend::changePassword(const QString &folder, Password current, Password next,
                                        PasswordAnswer answer)
{
    received << current.text().toString() << next.text().toString();
    const PasswordChange result = passwords.value(folder) != current.text()
            ? PasswordChange::WrongPassword
            : changeEndsWith;
    if (result == PasswordChange::Done)
        passwords[folder] = received.last();
    QTimer::singleShot(delay, this, [this, answer, result] {
        if (beforeChangeEnds)
            beforeChangeEnds();
        answer(result);
    });
}

void RememberingBackend::answerLater(const Answer &answer, bool ok)
{
    QTimer::singleShot(delay, this, [answer, ok] { answer(ok); });
}

std::optional<ProfileSettings> FakeSettingsStore::settings(const QUuid &id) const
{
    const ProfileSession *session = m_sessions.session(id);
    if (!session || session->state() != ProfileSession::State::Unlocked)
        return std::nullopt;
    return m_settings.value(id);
}

bool FakeSettingsStore::setSettings(const QUuid &id, const ProfileSettings &settings)
{
    if (failsToStore || !this->settings(id))
        return false;
    m_settings[id] = settings;
    return true;
}

void FakeProfiles::setDelay(int delay)
{
    m_backend.delay = delay;
    emit delayChanged();
}

void FakeProfiles::setFailsToLock(bool fails)
{
    failsToLock = m_backend.failsToLock = fails;
    emit failsToLockChanged();
}

void FakeProfiles::setRefusesToCreate(bool refuses)
{
    m_backend.refusesToCreate = refuses;
    emit refusesToCreateChanged();
}

void FakeProfiles::setFailsToRemove(bool fails)
{
    m_backend.failsToRemove = fails;
    emit failsToRemoveChanged();
}

void FakeProfiles::setFailsToStore(bool fails)
{
    m_settings.failsToStore = fails;
    emit failsToStoreChanged();
}

void FakeProfiles::add(const QString &handle, const QString &password)
{
    const std::optional<QUuid> id = m_registry.prepareNew();
    if (!id)
        return;
    const QString folder = m_registry.folderOf(*id);
    QDir().mkpath(folder);
    m_backend.passwords[folder] = password;
    m_registry.add(*id, handle,
                   ProfilePicture::fromFile(u":/qt/qml/Wakaba/Fakes/fakes/pictures/"_s + handle
                                            + u".svg"_s));
    if (m_controller.selected().isNull())
        m_controller.show(*id);
}

void FakeProfiles::lock(const QString &handle, int reason)
{
    for (const Profile &profile : m_registry.profiles()) {
        if (profile.handle == handle)
            m_sessions.session(profile.id)->lock(ProfileSession::LockReason(reason));
    }
}

QUrl FakeProfiles::pictureFile(bool usable)
{
    const QString path = m_directory.filePath(usable ? u"red.png"_s : u"text.png"_s);
    if (usable) {
        QImage image(300, 200, QImage::Format_RGB32);
        image.fill(Qt::red);
        image.save(path);
    } else {
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.write("no picture");
    }
    return QUrl::fromLocalFile(path);
}

} // namespace wakaba
