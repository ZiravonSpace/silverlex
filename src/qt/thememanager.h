// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_QT_THEMEMANAGER_H
#define BITCOIN_QT_THEMEMANAGER_H

#include <QColor>
#include <QIcon>
#include <QObject>
#include <QPalette>
#include <QString>

class QApplication;

/**
 * Central theme (Dark / Light) and coin identity / case manager
 * compatible with Qt 5.9.8 and C++11.
 */
class ThemeManager : public QObject
{
    Q_OBJECT

public:
    enum class ThemeMode {
        Dark = 0,
        Light = 1
    };

    enum class CaseMode {
        Upper = 0,
        Title = 1,
        Lower = 2
    };

    enum class VectorIcon {
        Explorer = 0,
        Settings,
        Console,
        Peers,
        Overview,
        Send,
        Receive,
        Transactions,
        Sun,
        Moon,
        Power,
        Cpu,
        Gpu,
        Wallet
    };

    struct PaletteColors {
        QColor windowBg;
        QColor windowBgAlt;
        QColor sidebarBg;
        QColor sidebarBorder;
        QColor sidebarHover;
        QColor sidebarActiveTop;
        QColor sidebarActiveBottom;
        QColor cardBg;
        QColor cardBorder;
        QColor cardSubBg;
        QColor statusOnlineBg;
        QColor statusOnlineBorder;
        QColor statusOfflineBg;
        QColor statusOfflineBorder;
        QColor textPrimary;
        QColor textSecondary;
        QColor textMuted;
        QColor accent;
        QColor accentSecondary;
        QColor positive;
        QColor warning;
        QColor danger;
        QColor inputBg;
        QColor inputBorder;
        QColor tableAltBg;
        QColor logBg;
        QColor logText;
        QColor statusBarBg;
    };

    static ThemeManager* instance();

    void reloadFromSettings();

    ThemeMode themeMode() const { return m_theme; }
    bool isDarkMode() const { return m_theme == ThemeMode::Dark; }
    void setThemeMode(ThemeMode mode);
    void toggleTheme();

    CaseMode caseMode() const { return m_case; }
    void setCaseMode(CaseMode mode);
    void cycleCaseMode();

    const PaletteColors& colors() const;

    QString chainName() const;
    QString chainTicker() const;
    QString chainSymbol() const;
    QString chainTickerForCase(CaseMode mode) const;
    QString chainSymbolForCase(CaseMode mode) const;
    QString windowTitleText() const;
    QString consensusTitleText() const;
    QString consensusSubText(bool mwebActive, double difficulty, int64_t targetSpacingSecs) const;
    QString caseModeLabel() const;

    /** Apply palette + global stylesheet for Qt 5.9.8 widgets */
    void applyTheme(QApplication* app = nullptr) const;
    QString buildStyleSheet() const;
    QPalette buildPalette() const;

    /** Recolor monochrome Qt resource icons while keeping colorful artwork intact */
    QIcon themedIcon(const QString& resourcePath) const;
    QIcon tintedIcon(const QString& resourcePath, const QColor& color) const;
    QIcon recolorIconIfMonochrome(const QIcon& icon, const QColor& color) const;
    QIcon vectorIcon(VectorIcon kind, const QColor& color = QColor(), int sizePx = 18) const;

Q_SIGNALS:
    void themeChanged(bool isDark);
    void caseModeChanged(int newCaseMode);

private:
    explicit ThemeManager(QObject* parent = nullptr);

    ThemeMode m_theme{ThemeMode::Dark};
    CaseMode m_case{CaseMode::Upper};
};

#endif // BITCOIN_QT_THEMEMANAGER_H
