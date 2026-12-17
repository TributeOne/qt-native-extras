// SPDX-License-Identifier: BSD-3-Clause
#pragma once

// Native menus of Qt's platform interface (QPA) that show nothing and keep what Qt puts into
// them, for a platform without them (offscreen). TestMenuTheme stands in for the platform's
// theme while it lives: a Menu with popupType Popup.Native then goes through Qt's own
// native-menu code (QQuickMenuPrivate, QQuickNativeMenuItem) into TestPlatformMenu.

#include <QtGui/private/qguiapplication_p.h>
#include <QtGui/qpa/qplatformmenu.h>
#include <QtGui/qpa/qplatformtheme.h>

#include <QList>
#include <QString>
#include <QStringList>

namespace NativeExtras {

class TestPlatformMenu;

// every native menu shown, and every one deleted, while the test runs
inline int s_testPlatformMenuShows = 0;
inline int s_testPlatformMenusDeleted = 0;

class TestPlatformMenuItem : public QPlatformMenuItem
{
public:
    ~TestPlatformMenuItem() override;

    void setText(const QString &text) override { m_text = text; }
    void setIcon(const QIcon &) override { }
    void setMenu(QPlatformMenu *menu) override;
    void setVisible(bool isVisible) override { m_visible = isVisible; }
    void setIsSeparator(bool isSeparator) override { m_separator = isSeparator; }
    void setFont(const QFont &) override { }
    void setRole(MenuRole) override { }
    void setCheckable(bool) override { }
    void setChecked(bool) override { }
#if QT_CONFIG(shortcut)
    void setShortcut(const QKeySequence &) override { }
#endif
    void setEnabled(bool) override { }
    void setIconSize(int) override { }

    QString m_text;
    bool m_visible = true;
    bool m_separator = false;
    TestPlatformMenu *m_subMenu = nullptr;
    TestPlatformMenu *m_owner = nullptr;
};

class TestPlatformMenu : public QPlatformMenu
{
public:
    ~TestPlatformMenu() override
    {
        ++s_testPlatformMenusDeleted;
        for (TestPlatformMenuItem *item : std::as_const(m_items))
            item->m_owner = nullptr;
    }

    void insertMenuItem(QPlatformMenuItem *menuItem, QPlatformMenuItem *before) override
    {
        auto *item = static_cast<TestPlatformMenuItem *>(menuItem);
        item->m_owner = this;
        const qsizetype index = m_items.indexOf(static_cast<TestPlatformMenuItem *>(before));
        m_items.insert(index < 0 ? m_items.size() : index, item);
    }
    void removeMenuItem(QPlatformMenuItem *menuItem) override
    {
        auto *item = static_cast<TestPlatformMenuItem *>(menuItem);
        item->m_owner = nullptr;
        m_items.removeOne(item);
    }
    void syncMenuItem(QPlatformMenuItem *) override { }
    void syncSeparatorsCollapsible(bool) override { }
    void setText(const QString &) override { }
    void setIcon(const QIcon &) override { }
    void setEnabled(bool) override { }
    void setVisible(bool) override { }
    void showPopup(const QWindow *, const QRect &, const QPlatformMenuItem *) override
    {
        shown = entries();
        ++shows;
        ++s_testPlatformMenuShows;
    }
    // as the system does when its menu closes
    void dismiss() override { emit aboutToHide(); }
    QPlatformMenuItem *menuItemAt(int position) const override { return m_items.value(position); }
    QPlatformMenuItem *menuItemForTag(quintptr tag) const override
    {
        for (TestPlatformMenuItem *item : m_items) {
            if (item->tag() == tag)
                return item;
        }
        return nullptr;
    }
    QPlatformMenuItem *createMenuItem() const override { return new TestPlatformMenuItem; }
    QPlatformMenu *createSubMenu() const override { return new TestPlatformMenu; }

    // What the system would show: the visible items, "-" for a separator, a submenu as
    // "Title[entries]"
    QStringList entries() const
    {
        QStringList list;
        for (const TestPlatformMenuItem *item : m_items) {
            if (!item->m_visible)
                continue;
            QString text = item->m_separator ? QStringLiteral("-") : item->m_text;
            if (item->m_subMenu)
                text += u'[' + item->m_subMenu->entries().join(u',') + u']';
            list.append(text);
        }
        return list;
    }

    QStringList shown; // entries() when it last opened
    int shows = 0;

private:
    QList<TestPlatformMenuItem *> m_items;
};

inline TestPlatformMenuItem::~TestPlatformMenuItem()
{
    if (m_owner)
        m_owner->removeMenuItem(this);
}

inline void TestPlatformMenuItem::setMenu(QPlatformMenu *menu)
{
    m_subMenu = static_cast<TestPlatformMenu *>(menu);
}

// The platform's theme with native menus; everything else is the theme it replaces
class TestMenuTheme : public QPlatformTheme
{
public:
    TestMenuTheme() : m_original(QGuiApplicationPrivate::platform_theme)
    {
        QGuiApplicationPrivate::platform_theme = this;
    }
    ~TestMenuTheme() override { QGuiApplicationPrivate::platform_theme = m_original; }

    QPlatformMenuItem *createPlatformMenuItem() const override { return new TestPlatformMenuItem; }
    QPlatformMenu *createPlatformMenu() const override
    {
        auto *menu = new TestPlatformMenu;
        menus.append(menu);
        return menu;
    }

    const QPalette *palette(Palette type) const override { return m_original->palette(type); }
    const QFont *font(Font type) const override { return m_original->font(type); }
    QVariant themeHint(ThemeHint hint) const override { return m_original->themeHint(hint); }

    // the top menus made, oldest first; Qt owns them
    mutable QList<TestPlatformMenu *> menus;

private:
    QPlatformTheme *m_original;
};

} // namespace NativeExtras
