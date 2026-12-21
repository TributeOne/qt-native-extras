// SPDX-License-Identifier: BSD-3-Clause
#include "textscale.h"
#include "textscale_p.h"

#include <QList>
#include <QPointer>

namespace NativeExtras {

namespace {

// everything runs on the GUI thread, where QML creates its singletons
struct TextScaleState
{
    QList<TextScale *> attached;
    QString category; // the last step applied; a new instance starts with it
};

// Made on first use and never destroyed: an instance destroyed during the static destruction
// at exit (a singleton of an engine that outlives main()) still detaches from a live list.
TextScaleState &state()
{
    static TextScaleState *const s = new TextScaleState;
    return *s;
}

} // namespace

TextScale::TextScale(QObject *parent)
    : QObject(parent)
{
    TextScaleBackend::attach(this);
}

TextScale::~TextScale()
{
    TextScaleBackend::detach(this);
}

void TextScale::set(const QString &category, qreal factor)
{
    const bool categoryChanged = category != m_category;
    const bool factorChanged = !qFuzzyCompare(factor, m_factor);
    m_category = category;
    m_factor = factor;
    // a handler of the first signal may delete this instance (tear down its engine)
    const QPointer<TextScale> self(this);
    if (categoryChanged)
        emit this->categoryChanged();
    if (factorChanged && self)
        emit this->factorChanged();
}

void TextScaleBackend::attach(TextScale *scale)
{
    TextScaleState &s = state();
    if (!s.attached.contains(scale))
        s.attached.append(scale);
    // in the constructor: nobody is connected yet, so nothing to tell
    scale->m_category = s.category;
    scale->m_factor = textScaleFactor(s.category);
    observePlatform();
}

void TextScaleBackend::detach(TextScale *scale)
{
    state().attached.removeAll(scale);
}

void TextScaleBackend::apply(const QString &category)
{
    TextScaleState &s = state();
    s.category = isTextScaleCategory(category) ? category : QString();
    const QString current = s.category;
    const qreal factor = textScaleFactor(current);
    // a copy: a handler of the signals may delete an instance, or create one
    const QList<TextScale *> attached = s.attached;
    for (TextScale *scale : attached) {
        // a handler applied a newer step: that apply() has reached every instance
        if (s.category != current)
            return;
        if (s.attached.contains(scale))
            scale->set(current, factor);
    }
}

qsizetype TextScaleBackend::attachedCount()
{
    return state().attached.size();
}

} // namespace NativeExtras
