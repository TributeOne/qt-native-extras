// SPDX-License-Identifier: BSD-3-Clause
// Derived from Flutter, see texttaps_p.h.
#include "texttaps_p.h"

#include <QGuiApplication>
#include <QInputMethod>
#include <QLineF>
#include <QMouseEvent>
#include <QQuickItem>
#include <QScopedValueRollback>
#include <QTextBoundaryFinder>
#include <QTimer>

#include <algorithm>

namespace NativeExtras {

namespace {

constexpr qint64 kDoubleTapTimeout = 300; // ms, from a lift to the next touch
constexpr double kDoubleTapSlop = 100.0;
constexpr double kTouchSlop = 18.0;
constexpr int kEchoNormal = 0; // TextInput.Normal

TextRange allOf(const QString &text) { return { 0, int(text.size()) }; }

// the range around a character by the rules of Unicode, a run of spaces in one piece
TextRange boundariesAt(const QString &text, int character)
{
    const auto isSpace = [&text](int i) { return text.at(i).isSpace(); };
    int start = character;
    int end = character + 1;
    if (isSpace(character)) {
        while (start > 0 && isSpace(start - 1))
            --start;
        while (end < text.size() && isSpace(end))
            ++end;
        return { start, end };
    }
    QTextBoundaryFinder finder(QTextBoundaryFinder::Word, text);
    finder.setPosition(character);
    start = finder.isAtBoundary() ? character : int(finder.toPreviousBoundary());
    finder.setPosition(character);
    end = int(finder.toNextBoundary());
    return { start, end < 0 ? int(text.size()) : end };
}

// its private class has no public type, but these are invokable (QQuickTextInput, QQuickTextEdit)
bool isSelectableText(const QQuickItem *item)
{
    return item->property("selectByMouse").toBool()
            && item->metaObject()->indexOfMethod("select(int,int)") >= 0
            && item->metaObject()->indexOfMethod("positionToRectangle(int)") >= 0;
}

int positionAt(QQuickItem *field, const QPointF &point)
{
    int position = 0;
    if (field->metaObject()->indexOfMethod("positionAt(qreal,qreal)") >= 0) {
        QMetaObject::invokeMethod(field, "positionAt", Q_RETURN_ARG(int, position),
                                  Q_ARG(qreal, point.x()), Q_ARG(qreal, point.y()));
        return position;
    }
    // before Qt 6.11 TextInput has it for QML only
    QVariant answer;
    QMetaObject::invokeMethod(field, "inputMethodQuery", Q_RETURN_ARG(QVariant, answer),
                              Q_ARG(Qt::InputMethodQuery, Qt::ImCursorPosition),
                              Q_ARG(QVariant, point));
    return answer.toInt();
}

QRectF cursorAt(QQuickItem *field, int position)
{
    QRectF rect;
    QMetaObject::invokeMethod(field, "positionToRectangle", Q_RETURN_ARG(QRectF, rect),
                              Q_ARG(int, position));
    return rect;
}

bool isHidden(const QQuickItem *field)
{
    const QVariant echoMode = field->property("echoMode");
    return echoMode.isValid() && echoMode.toInt() != kEchoNormal;
}

} // namespace

TextRange wordAt(const QString &text, int position, int character)
{
    if (position >= text.size() || character >= text.size())
        return { int(text.size()), int(text.size()) };
    const TextRange word = boundariesAt(text, character);
    if (character == 0 || !text.at(character).isSpace())
        return word;
    if (word.start > 0)
        return { boundariesAt(text, word.start - 1).start, position };
    if (word.end < text.size())
        return { position, boundariesAt(text, word.end).end };
    return { position, position };
}

TextRange paragraphAt(const QString &text, int position)
{
    const auto ends = [&text](int i) {
        return text.at(i) == QLatin1Char('\n') || text.at(i) == QChar::ParagraphSeparator;
    };
    int start = std::min(position, int(text.size()));
    int end = start;
    while (start > 0 && !ends(start - 1))
        --start;
    while (end < text.size() && !ends(end))
        ++end;
    return { start, std::min(end + 1, int(text.size())) };
}

TextTaps::TextTaps(EditMenu *menu, QObject *parent)
    : QObject(parent), m_menu(menu), m_menuAtField(menu)
{
    qGuiApp->installEventFilter(this);
}

bool TextTaps::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease: {
        auto *item = qobject_cast<QQuickItem *>(watched);
        const auto *mouse = static_cast<QMouseEvent *>(event);
        // Qt Quick's items of text take a finger as a mouse
        if (!item || mouse->pointingDevice()->type() != QInputDevice::DeviceType::TouchScreen)
            break;
        if (event->type() == QEvent::MouseButtonRelease) {
            if (item == m_field)
                released(mouse);
        } else if (isSelectableText(item)) {
            pressed(item, mouse);
        } else {
            reset();
        }
        break;
    }
    case QEvent::MouseButtonDblClick:
        // The field turns down one that is not from a mouse, and Qt Quick then ends the touch for
        // it: the end of this tap would not arrive. The field has it first, for its own signals.
        if (watched == m_field && m_taps > 1 && !m_passingOn) {
            const QScopedValueRollback<bool> passingOn(m_passingOn, true);
            QCoreApplication::sendEvent(watched, event);
            event->accept();
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

void TextTaps::reset()
{
    m_field = nullptr;
    m_taps = 0;
    m_lifted = -1;
}

void TextTaps::pressed(QQuickItem *field, const QMouseEvent *event)
{
    const QPointF at = event->scenePosition();
    const bool next = field == m_field && m_lifted >= 0
            && qint64(event->timestamp()) - m_lifted <= kDoubleTapTimeout
            && QLineF(m_at, at).length() <= kDoubleTapSlop;
    m_field = field;
    m_at = at;
    m_taps = next ? std::min(m_taps + 1, 3) : 1;
    m_lifted = -1;
    if (m_taps < 2)
        return;
    // After the field has had the event: it remembers whether something was selected before, and
    // takes the selection away at the end of the touch if so.
    QMetaObject::invokeMethod(this, [this, at] {
        choose(at);
        select();
    }, Qt::QueuedConnection);
}

void TextTaps::released(const QMouseEvent *event)
{
    if (QLineF(m_at, event->scenePosition()).length() > kTouchSlop) { // a drag
        reset();
        return;
    }
    m_lifted = qint64(event->timestamp());
    if (m_taps < 2)
        return;
    QMetaObject::invokeMethod(this, &TextTaps::select, Qt::QueuedConnection);
    // Qt opens or closes its menu at each tap in the field; what it does is done by then
    QTimer::singleShot(100, this, &TextTaps::openMenu);
}

void TextTaps::choose(const QPointF &at)
{
    m_range = {};
    if (!m_field)
        return;
    QGuiApplication::inputMethod()->commit(); // what is being composed is not in the text yet
    QString text;
    QMetaObject::invokeMethod(m_field, "getText", Q_RETURN_ARG(QString, text), Q_ARG(int, 0),
                              Q_ARG(int, m_field->property("length").toInt()));
    const QPointF point = m_field->mapFromScene(at);
    const int position = positionAt(m_field, point);
    // between which two of the cursor's places the finger is, in either writing direction
    int character = position;
    if (position > 0) {
        const QRectF here = cursorAt(m_field, position);
        const QRectF before = cursorAt(m_field, position - 1);
        const double y = before.center().y();
        const bool sameLine = y > here.top() && y < here.bottom();
        if (sameLine && (point.x() < here.x()) == (before.x() < here.x()))
            character = position - 1;
    }
    if (isHidden(m_field))
        m_range = position < text.size() || m_taps == 3 ? allOf(text) : TextRange();
    else if (m_taps == 2)
        m_range = wordAt(text, position, character);
    else if (m_field->property("lineCount").isValid()) // a TextEdit
        m_range = paragraphAt(text, position);
    else
        m_range = allOf(text);
}

void TextTaps::select()
{
    if (!m_field || m_taps < 2 || m_range.isEmpty())
        return;
    m_menuAtField.leave();
    QMetaObject::invokeMethod(m_field, "select", Q_ARG(int, m_range.start),
                              Q_ARG(int, m_range.end));
}

void TextTaps::openMenu()
{
    if (!m_menu || !m_field || m_range.isEmpty() || isHidden(m_field))
        return;
    m_menu->whenClosed(this, [this] {
        if (m_field && m_field->hasActiveFocus() && !m_menu->isOpen()
            && !m_field->property("selectedText").toString().isEmpty()) {
            m_menuAtField.show(m_field);
        }
    });
}

} // namespace NativeExtras
