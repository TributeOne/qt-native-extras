// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QString>
#include <QtQmlIntegration/qqmlintegration.h>

namespace NativeExtras {

class TextScaleBackend;

// The text size the user chose in the system's settings, as a factor for the text sizes an app
// or a style sets itself, as Flutter's MediaQuery.textScaleFactor:
//
//     Text { font.pixelSize: 17 * TextScale.factor }
//
// On iOS it follows Dynamic Type (the preferred content size category) while the app runs,
// with the Flutter engine's table: the body size of the chosen step over 17, the body size of
// the default step "large". Elsewhere, and in an app extension, `factor` is 1.0 and `category`
// is empty.
//
// Qt's own theme fonts already follow Dynamic Type on iOS when an app sets no font; `factor`
// on top of Qt's default font would scale twice.
class TextScale : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(qreal factor READ factor NOTIFY factorChanged FINAL)
    // the system's step: "extraSmall" to "extraExtraExtraLarge", "accessibilityMedium" to
    // "accessibilityExtraExtraExtraLarge"; empty when unknown or not on iOS
    Q_PROPERTY(QString category READ category NOTIFY categoryChanged FINAL)

public:
    explicit TextScale(QObject *parent = nullptr);
    ~TextScale() override;

    qreal factor() const { return m_factor; }
    QString category() const { return m_category; }

Q_SIGNALS:
    void factorChanged();
    void categoryChanged();

private:
    friend class TextScaleBackend; // textscale_p.h
    friend class TextScaleTest; // tests/auto/textscaletest.cpp; not part of the library

    void set(const QString &category, qreal factor);

    QString m_category;
    qreal m_factor = 1.0;
};

} // namespace NativeExtras
