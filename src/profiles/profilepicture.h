// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

#include <optional>
#include <utility>

namespace wakaba {

enum class PictureProblem {
    None,
    // The file, or the picture in it, is larger than we want to open.
    TooLarge,
    Unreadable,
};

// The picture of a profile: our own square copy, cut from the middle of the
// original. Nothing else of the original is in it, neither its name nor what was
// written into it (place, camera, comments).
class ProfilePicture
{
public:
    // The width and height in pixels.
    static constexpr int side = 256;
    static constexpr qint64 largestFile = 20 * 1024 * 1024;
    static constexpr qint64 mostPixels = 64'000'000;

    // Reads any picture Qt can read; of a moving one, the first frame. Returns
    // nothing if that fails, and says why in problem.
    static std::optional<ProfilePicture> fromFile(const QString &path,
                                                  PictureProblem *problem = nullptr);

    // The picture as a PNG file.
    QByteArray png() const { return m_png; }

    // A supplied icon travels with the same creation request as an imported
    // picture, but needs no copy in the pictures folder.
    static ProfilePicture icon(QString id)
    {
        ProfilePicture picture(QByteArray{});
        picture.m_icon = std::move(id);
        return picture;
    }
    QString iconId() const { return m_icon; }

private:
    explicit ProfilePicture(QByteArray png) : m_png(std::move(png)) { }

    QByteArray m_png;
    QString m_icon;
};

} // namespace wakaba
