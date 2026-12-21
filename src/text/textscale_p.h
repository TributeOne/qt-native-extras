// SPDX-License-Identifier: BSD-3-Clause
// Private: the platform part of TextScale (textscale_ios.mm; elsewhere textscale_stub.cpp) and
// the table of the system's text sizes.
//
// The table is derived from the Flutter engine (https://github.com/flutter/flutter), version
// 3.41.7: engine/src/flutter/shell/platform/darwin/ios/framework/Source/FlutterViewController.mm
// :2288-2345 (textScaleFactor). Copyright 2013 The Flutter Authors. All rights reserved. Used
// under the BSD 3-Clause License, see THIRD_PARTY_NOTICES.md. The Qt integration and all
// changes are part of this project (BSD-3-Clause, see LICENSE).
#pragma once

#include <QString>
#include <QStringView>

#include <array>

namespace NativeExtras {

class TextScale;

struct TextScaleStep
{
    const char16_t *category;
    qreal bodySize; // the point size of body text at this step
};

// Flutter's approximation of Apple's typography guidelines (FlutterViewController.mm:2299-2314):
// the body size of each step; the factor is its ratio to the default step "large", 17 points.
// Linear, without a limit and the same for the accessibility steps, as in Flutter.
inline constexpr std::array<TextScaleStep, 12> kTextScaleSteps{ {
        { u"extraSmall", 14 },
        { u"small", 15 },
        { u"medium", 16 },
        { u"large", 17 },
        { u"extraLarge", 19 },
        { u"extraExtraLarge", 21 },
        { u"extraExtraExtraLarge", 23 },
        { u"accessibilityMedium", 28 },
        { u"accessibilityLarge", 33 },
        { u"accessibilityExtraLarge", 40 },
        { u"accessibilityExtraExtraLarge", 47 },
        { u"accessibilityExtraExtraExtraLarge", 53 },
} };

inline constexpr qreal kTextScaleDefaultBodySize = 17;

inline const TextScaleStep *textScaleStep(QStringView category)
{
    for (const TextScaleStep &step : kTextScaleSteps) {
        if (category == QStringView(step.category))
            return &step;
    }
    return nullptr;
}

inline bool isTextScaleCategory(QStringView category)
{
    return textScaleStep(category) != nullptr;
}

// 1.0 for a step the table does not know (FlutterViewController.mm:2342-2344)
inline qreal textScaleFactor(QStringView category)
{
    const TextScaleStep *step = textScaleStep(category);
    return step ? step->bodySize / kTextScaleDefaultBodySize : 1.0;
}

class TextScaleBackend
{
public:
    // Every live TextScale follows the system (QML creates one singleton per engine); a new
    // one starts with the current value.
    static void attach(TextScale *scale);
    static void detach(TextScale *scale);
    // the system's step changed to `category` (a name of the table; anything else reads as
    // unknown): every attached TextScale takes it, and tells only what changed
    static void apply(const QString &category);

private:
    friend class TextScaleTest; // tests/auto/textscaletest.cpp; not part of the library

    // the number of attached instances, for the test
    static qsizetype attachedCount();

    // the backend file's part, called at every attach: give the system's current step to
    // apply() and start observing it, once; nothing where there is nothing to observe
    static void observePlatform();
};

} // namespace NativeExtras
