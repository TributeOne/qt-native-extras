// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace NativeExtras {

class GlassBoxBackend;

// A box in the middle of the screen, over a dim, that shows an item of the app: a form, say,
// that the app draws itself and that should stand in a container of the system. On iOS 26
// and later the box is of the system's glass.
//
//     GlassBox {
//         id: box
//         contentItem: form
//         onDismissed: reason => form.reset()
//     }
//
// While the box is open, contentItem lies in the box and has the box's size; when the box has
// closed, the item is back where it was: at its former parent (or at none), before the same
// sibling, with its former place and size. The item keeps its engine, its bindings and
// whatever its place in the object tree gives it; what it took from the window it lay in or
// from its parents there (a font, a palette, a style's attached properties) it has to carry
// itself. The box is as wide as the system's alerts, whatever the item asks for (320; less
// only where the window is narrower than 352), and the item is laid out in that width. It is
// as high as the item then asks to be (implicitHeight), also when that changes, at most the
// room it has: an item that gets less height than it asks for has to scroll. The native box
// stands in the middle of the room between the upper safe area and the keyboard and moves
// with the keyboard, by the system's hand.
//
// The native box needs the system's glass: iOS 26 and later. Elsewhere nativeAvailable is
// false and open() shows nothing but a warning, unless the Qt Quick backend is asked for: the
// app shows its own dialog there.
class GlassBox : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The item to show. Read at open(): a change while the box is open counts from the
    // next opening. One item is in one container of the module at a time.
    Q_PROPERTY(QQuickItem *contentItem READ contentItem WRITE setContentItem NOTIFY
                       contentItemChanged FINAL)
    // The backend asked for. Automatic is Native. QtQuick: a pane of Qt Quick Controls in the
    // window's overlay, for an app's tests on a desktop and for systems without the glass.
    Q_PROPERTY(Backend backend READ backend WRITE setBackend NOTIFY backendChanged FINAL)
    // The backend the next open() uses: QtQuick if that is asked for, else Native, which
    // shows a box only where nativeAvailable
    Q_PROPERTY(Backend activeBackend READ activeBackend NOTIFY activeBackendChanged FINAL)
    Q_PROPERTY(bool nativeAvailable READ nativeAvailable CONSTANT FINAL)
    // from open() until close() or another dismissal
    Q_PROPERTY(bool opened READ isOpened NOTIFY openedChanged FINAL)
    // Whether a press beside the box closes it. Without it the press is only told
    // (outsidePressed), and the app decides.
    Q_PROPERTY(bool dismissOnOutsidePress READ dismissOnOutsidePress WRITE
                       setDismissOnOutsidePress NOTIFY dismissOnOutsidePressChanged FINAL)
    // The look of the native glass: Qt.ColorScheme.Unknown (the default) is the system's
    // appearance, Light and Dark are for an item that brings its own colors whatever the
    // system's appearance is. Read at open().
    Q_PROPERTY(Qt::ColorScheme colorScheme READ colorScheme WRITE setColorScheme NOTIFY
                       colorSchemeChanged FINAL)

public:
    enum Backend { Automatic, Native, QtQuick };
    Q_ENUM(Backend)
    // OutsidePress: a press beside the box, with dismissOnOutsidePress. Closed: close().
    // Withdrawn: the box could not stay: its item or the window it was shown over was
    // deleted, or the system took what presented it away.
    enum DismissReason { OutsidePress, Closed, Withdrawn };
    Q_ENUM(DismissReason)

    explicit GlassBox(QObject *parent = nullptr);
    ~GlassBox() override;

    QQuickItem *contentItem() const { return m_contentItem; }
    void setContentItem(QQuickItem *item);
    Backend backend() const { return m_backend; }
    void setBackend(Backend backend);
    Backend activeBackend() const { return m_backend == QtQuick ? QtQuick : Native; }
    static bool nativeAvailable();
    bool isOpened() const { return m_opened; }
    bool dismissOnOutsidePress() const { return m_dismissOnOutsidePress; }
    void setDismissOnOutsidePress(bool dismiss);
    Qt::ColorScheme colorScheme() const { return m_colorScheme; }
    void setColorScheme(Qt::ColorScheme scheme);

    // Shows the box with contentItem in it and gives the item the keyboard focus (the native
    // box when it has appeared, a moment after open() returned). Does nothing while it is
    // open; without an item, with an item that is in another container, without a window to
    // show it over and where the backend has no box it warns and `opened` stays false. A box
    // that is still on its way out after close() goes at once, without its closed() (which
    // comes only if the new box cannot be shown after all).
    Q_INVOKABLE void open();
    // Closes it: dismissed(Closed) follows at once, closed() when the box has gone from the
    // screen.
    Q_INVOKABLE void close();

signals:
    void contentItemChanged();
    void backendChanged();
    void activeBackendChanged();
    void openedChanged();
    void dismissOnOutsidePressChanged();
    void colorSchemeChanged();
    // a press beside the box, on the dim
    void outsidePressed();
    // the box is no longer open, after openedChanged: it is closing, or (Withdrawn) gone
    void dismissed(NativeExtras::GlassBox::DismissReason reason);
    // The box has gone from the screen and the item is back. Not when an open() came first,
    // while the box was closing or from a handler of dismissed(): the box is open again then.
    void closed();

private:
    friend class TestGlassBoxBackend; // tests/auto/testglassboxbackend.h; not part of the library

    // the item the box belongs to: its first ancestor that is an item in a window
    QQuickItem *anchor() const;
    void end(DismissReason reason);
    void gone();
    void drop();

    QPointer<QQuickItem> m_contentItem;
    Backend m_backend = Automatic;
    std::unique_ptr<GlassBoxBackend> m_backendInUse; // from open() until the box has gone
    std::unique_ptr<GlassBoxBackend> m_testBackend; // used by the next open() instead
    QPointer<QQuickItem> m_shownItem; // the item of the box that is there
    Qt::ColorScheme m_colorScheme = Qt::ColorScheme::Unknown;
    bool m_opened = false;
    bool m_showing = false; // inside the backend's show()
    bool m_closeAsked = false; // close() came inside it
    bool m_dismissOnOutsidePress = true;
};

} // namespace NativeExtras
