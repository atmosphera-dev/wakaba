// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QtQmlIntegration/qqmlintegration.h>

namespace wakaba {

// Knows how high each row of a model is before there is an item for it. A RowView tells it
// what happens to the rows.
class RowMeasure : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("A measure needs rows of a certain kind")

public:
    using QObject::QObject;

    // The rows are all new. The model can be null.
    virtual void reset(const QAbstractItemModel *model) = 0;
    // These have already happened in the model.
    virtual void insert(const QAbstractItemModel &model, int row, int count) = 0;
    virtual void remove(int row, int count) = 0;
    virtual void update(const QAbstractItemModel &model, int row, int count) = 0;

    virtual double height(int row, double width) const = 0;

signals:
    // All heights may be different.
    void changed();
};

} // namespace wakaba
