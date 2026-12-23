// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

namespace NativeExtras {

class SheetBackend;

// A sheet from the lower edge of the screen that shows an item of the app: a list to choose
// from, the details of something, a form. On iOS 26 and later it is the system's sheet, with
// the system's material, corners, grabber and dim, and the system's gestures.
//
//     Sheet {
//         id: sheet
//         contentItem: list
//         dismissible: !list.busy
//         onDismissed: reason => list.reset()
//     }
//
// While the sheet is open, contentItem lies in the sheet and has the sheet's size; when the
// sheet has closed, the item is back where it was, as with a GlassBox. The item is laid out
// as wide as the window the sheet is shown over. The sheet is as high as the item then asks
// to be (implicitHeight), also when that changes, at most what the system gives a sheet: an
// item that gets less height than it asks for has to scroll. The item fills the sheet down to
// its lower edge; the room it keeps free for the system's grabber at the top and for the
// home indicator at the bottom is its own. A native sheet that does not reach its largest
// height floats: the system shows it, and all it holds, a little smaller than it is laid
// out. The system makes the sheet higher by the keyboard, and the item ends at the keyboard.
//
// A person sends a native sheet away with a swipe down or a press beside it. A drag up or
// down on the item moves the sheet, except over a Flickable that can scroll: there it
// scrolls, and only a drag down from the Flickable's beginning moves the sheet. A drag
// sideways is the item's.
//
// The native sheet exists on iOS 26 and later. Elsewhere nativeAvailable is false and open()
// shows nothing but a warning, unless the Qt Quick backend is asked for: the app shows its
// own sheet there.
class Sheet : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The item to show. Read at open(): a change while the sheet is open counts from the
    // next opening. One item is in one container (a Sheet, a GlassBox) at a time.
    Q_PROPERTY(QQuickItem *contentItem READ contentItem WRITE setContentItem NOTIFY
                       contentItemChanged FINAL)
    // The backend asked for. Automatic is Native. QtQuick: a pane of Qt Quick Controls at the
    // lower edge of the window's overlay, for an app's tests on a desktop and for systems
    // without the native sheet.
    Q_PROPERTY(Backend backend READ backend WRITE setBackend NOTIFY backendChanged FINAL)
    // The backend the next open() uses: QtQuick if that is asked for, else Native, which
    // shows a sheet only where nativeAvailable
    Q_PROPERTY(Backend activeBackend READ activeBackend NOTIFY activeBackendChanged FINAL)
    Q_PROPERTY(bool nativeAvailable READ nativeAvailable CONSTANT FINAL)
    // from open() until close() or another dismissal
    Q_PROPERTY(bool opened READ isOpened NOTIFY openedChanged FINAL)
    // Whether a person may send the sheet away, with a swipe or a press beside it. Without
    // it only close() closes the sheet: for a form while its call runs. Counts at once, also
    // for a sheet that is open.
    Q_PROPERTY(bool dismissible READ isDismissible WRITE setDismissible NOTIFY
                       dismissibleChanged FINAL)
    // The look of the native sheet: Qt.ColorScheme.Unknown (the default) is the system's
    // appearance, Light and Dark are for an item that brings its own colors whatever the
    // system's appearance is. Read at open().
    Q_PROPERTY(Qt::ColorScheme colorScheme READ colorScheme WRITE setColorScheme NOTIFY
                       colorSchemeChanged FINAL)

public:
    enum Backend { Automatic, Native, QtQuick };
    Q_ENUM(Backend)
    // Swipe, OutsidePress: a person sent the sheet away, with dismissible. Closed: close().
    // Withdrawn: the sheet could not stay: its item or the window it was shown over was
    // deleted, or the system took what presented it away.
    enum DismissReason { Swipe, OutsidePress, Closed, Withdrawn };
    Q_ENUM(DismissReason)

    explicit Sheet(QObject *parent = nullptr);
    ~Sheet() override;

    QQuickItem *contentItem() const { return m_contentItem; }
    void setContentItem(QQuickItem *item);
    Backend backend() const { return m_backend; }
    void setBackend(Backend backend);
    Backend activeBackend() const { return m_backend == QtQuick ? QtQuick : Native; }
    static bool nativeAvailable();
    bool isOpened() const { return m_opened; }
    bool isDismissible() const { return m_dismissible; }
    void setDismissible(bool dismissible);
    Qt::ColorScheme colorScheme() const { return m_colorScheme; }
    void setColorScheme(Qt::ColorScheme scheme);

    // Shows the sheet with contentItem in it and gives the item the keyboard focus (the
    // native sheet when it has come up, a moment after open() returned). Does nothing while
    // it is open; without an item, with an item that is in another container, without a
    // window to show it over and where the backend has no sheet it warns and `opened` stays
    // false. A sheet that is still on its way out after close() goes at once, without its
    // closed() (which comes only if the new sheet cannot be shown after all).
    Q_INVOKABLE void open();
    // Closes it: dismissed(Closed) follows at once, closed() when the sheet has gone from the
    // screen.
    Q_INVOKABLE void close();

signals:
    void contentItemChanged();
    void backendChanged();
    void activeBackendChanged();
    void openedChanged();
    void dismissibleChanged();
    void colorSchemeChanged();
    // The sheet is no longer open, after openedChanged. Closed: it is closing. The other
    // reasons: it has gone and the item is back; closed() follows at once.
    void dismissed(NativeExtras::Sheet::DismissReason reason);
    // The sheet has gone from the screen and the item is back. Not when an open() came first,
    // while the sheet was closing or from a handler of dismissed(): the sheet is open again
    // then.
    void closed();

private:
    friend class TestSheetBackend; // tests/auto/testsheetbackend.h; not part of the library

    void end();
    void gone(DismissReason reason);
    void drop();

    QPointer<QQuickItem> m_contentItem;
    Backend m_backend = Automatic;
    std::unique_ptr<SheetBackend> m_backendInUse; // from open() until the sheet has gone
    std::unique_ptr<SheetBackend> m_testBackend; // used by the next open() instead
    QPointer<QQuickItem> m_shownItem; // the item of the sheet that is there
    Qt::ColorScheme m_colorScheme = Qt::ColorScheme::Unknown;
    bool m_opened = false;
    bool m_showing = false; // inside the backend's show()
    bool m_closeAsked = false; // close() came inside it
    bool m_dismissible = true;
};

} // namespace NativeExtras
