// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/thememanager.h>

#include <QApplication>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <QSettings>

#include <cstdlib>

namespace {

// Per-chain branding constants (customized per repository: DEYE / DiamondLex / SilverLex)
const char* kChainNameUpper = "SILVERLEX";
const char* kChainNameTitle = "SilverLex";
const char* kChainNameLower = "silverlex";

const char* kTickerUpper = "SLT";
const char* kTickerLower = "slt";

// U+1E0E (capital) / U+1E0F (small) in UTF-8
const char* kSymbolUpperUtf8 = "\xC5\xA0";
const char* kSymbolLowerUtf8 = "\xC5\xA1";

const char* kWindowTitle = "SilverLex Core - Blockchain Node (v2.0)";
const char* kAccentHexDark = "#A8B8CC";
const char* kAccentAltHexDark = "#5B8FC9";
const char* kAccentHexLight = "#475569";
const char* kAccentAltHexLight = "#2563EB";

const char* kSettingsGroup = "ZiravonNodeUI";
const char* kSettingsThemeKey = "themeMode";
const char* kSettingsCaseKey = "caseMode";

ThemeManager::PaletteColors makeDarkPalette()
{
    ThemeManager::PaletteColors c;
    c.windowBg            = QColor("#121927");
    c.windowBgAlt         = QColor("#182235");
    c.sidebarBg           = QColor("#151D2C");
    c.sidebarBorder       = QColor("#25334C");
    c.sidebarHover        = QColor("#1F2B40");
    c.sidebarActiveTop    = QColor("#4A638D");
    c.sidebarActiveBottom = QColor("#2E4060");
    c.cardBg              = QColor("#1B2436");
    c.cardBorder          = QColor("#2C3B55");
    c.cardSubBg           = QColor("#151D2D");
    c.statusOnlineBg      = QColor("#162A2C");
    c.statusOnlineBorder  = QColor("#2B6A56");
    c.statusOfflineBg     = QColor("#2B1C23");
    c.statusOfflineBorder = QColor("#7A3342");
    c.textPrimary         = QColor("#F1F5F9");
    c.textSecondary       = QColor("#CBD5E1");
    c.textMuted           = QColor("#8D9EB8");
    c.accent              = QColor(kAccentHexDark);
    c.accentSecondary     = QColor(kAccentAltHexDark);
    c.positive            = QColor("#34D399");
    c.warning             = QColor("#FBBF24");
    c.danger              = QColor("#F87171");
    c.inputBg             = QColor("#101724");
    c.inputBorder         = QColor("#2D3D59");
    c.tableAltBg          = QColor("#172031");
    c.logBg               = QColor("#090D14");
    c.logText             = QColor("#CBD5E1");
    c.statusBarBg         = QColor("#0E1420");
    return c;
}

ThemeManager::PaletteColors makeLightPalette()
{
    ThemeManager::PaletteColors c;
    c.windowBg            = QColor("#F1F5F9");
    c.windowBgAlt         = QColor("#E8EEF6");
    c.sidebarBg           = QColor("#FFFFFF");
    c.sidebarBorder       = QColor("#DCE4EF");
    c.sidebarHover        = QColor("#F1F5FA");
    c.sidebarActiveTop    = QColor("#2563EB");
    c.sidebarActiveBottom = QColor("#1D4ED8");
    c.cardBg              = QColor("#FFFFFF");
    c.cardBorder          = QColor("#D6DFEC");
    c.cardSubBg           = QColor("#F8FAFC");
    c.statusOnlineBg      = QColor("#ECFDF5");
    c.statusOnlineBorder  = QColor("#34D399");
    c.statusOfflineBg     = QColor("#FEF2F2");
    c.statusOfflineBorder = QColor("#FCA5A5");
    c.textPrimary         = QColor("#0F172A");
    c.textSecondary       = QColor("#334155");
    c.textMuted           = QColor("#64748B");
    c.accent              = QColor(kAccentHexLight);
    c.accentSecondary     = QColor(kAccentAltHexLight);
    c.positive            = QColor("#059669");
    c.warning             = QColor("#D97706");
    c.danger              = QColor("#DC2626");
    c.inputBg             = QColor("#FFFFFF");
    c.inputBorder         = QColor("#CBD5E1");
    c.tableAltBg          = QColor("#F8FAFC");
    c.logBg               = QColor("#0F172A");
    c.logText             = QColor("#E2E8F0");
    c.statusBarBg         = QColor("#E6ECF4");
    return c;
}

bool isMostlyMonochrome(const QImage& img)
{
    for (int y = 0; y < img.height(); y += 2) {
        for (int x = 0; x < img.width(); x += 2) {
            const QRgb px = img.pixel(x, y);
            if (qAlpha(px) < 25) continue;
            const int r = qRed(px);
            const int g = qGreen(px);
            const int b = qBlue(px);
            if (std::abs(r - g) > 28 || std::abs(g - b) > 28 || std::abs(r - b) > 28) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

ThemeManager* ThemeManager::instance()
{
    static ThemeManager s_instance;
    return &s_instance;
}

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
{
    reloadFromSettings();
}

void ThemeManager::reloadFromSettings()
{
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    int savedTheme = settings.value(kSettingsThemeKey, static_cast<int>(ThemeMode::Dark)).toInt();
    int savedCase = settings.value(kSettingsCaseKey, static_cast<int>(CaseMode::Upper)).toInt();
    settings.endGroup();

    m_theme = (savedTheme == static_cast<int>(ThemeMode::Light)) ? ThemeMode::Light : ThemeMode::Dark;
    if (savedCase >= 0 && savedCase <= 2) {
        m_case = static_cast<CaseMode>(savedCase);
    } else {
        m_case = CaseMode::Upper;
    }
}

void ThemeManager::setThemeMode(ThemeMode mode)
{
    if (m_theme == mode) return;
    m_theme = mode;
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    settings.setValue(kSettingsThemeKey, static_cast<int>(m_theme));
    settings.endGroup();

    applyTheme(qApp);
    Q_EMIT themeChanged(isDarkMode());
}

void ThemeManager::toggleTheme()
{
    setThemeMode(isDarkMode() ? ThemeMode::Light : ThemeMode::Dark);
}

void ThemeManager::setCaseMode(CaseMode mode)
{
    if (m_case == mode) return;
    m_case = mode;
    QSettings settings;
    settings.beginGroup(kSettingsGroup);
    settings.setValue(kSettingsCaseKey, static_cast<int>(m_case));
    settings.endGroup();

    Q_EMIT caseModeChanged(static_cast<int>(m_case));
}

void ThemeManager::cycleCaseMode()
{
    if (m_case == CaseMode::Upper) {
        setCaseMode(CaseMode::Title);
    } else if (m_case == CaseMode::Title) {
        setCaseMode(CaseMode::Lower);
    } else {
        setCaseMode(CaseMode::Upper);
    }
}

const ThemeManager::PaletteColors& ThemeManager::colors() const
{
    static const PaletteColors s_dark = makeDarkPalette();
    static const PaletteColors s_light = makeLightPalette();
    return isDarkMode() ? s_dark : s_light;
}

QString ThemeManager::chainName() const
{
    switch (m_case) {
    case CaseMode::Upper: return QString::fromUtf8(kChainNameUpper);
    case CaseMode::Title: return QString::fromUtf8(kChainNameTitle);
    case CaseMode::Lower: return QString::fromUtf8(kChainNameLower);
    }
    return QString::fromUtf8(kChainNameUpper);
}

QString ThemeManager::chainTicker() const
{
    return chainTickerForCase(m_case);
}

QString ThemeManager::chainSymbol() const
{
    return chainSymbolForCase(m_case);
}

QString ThemeManager::chainTickerForCase(CaseMode mode) const
{
    return (mode == CaseMode::Lower)
        ? QString::fromUtf8(kTickerLower)
        : QString::fromUtf8(kTickerUpper);
}

QString ThemeManager::chainSymbolForCase(CaseMode mode) const
{
    return (mode == CaseMode::Lower)
        ? QString::fromUtf8(kSymbolLowerUtf8)
        : QString::fromUtf8(kSymbolUpperUtf8);
}

QString ThemeManager::windowTitleText() const
{
    return QString::fromUtf8(kWindowTitle);
}

QString ThemeManager::consensusTitleText() const
{
    return tr("Scrypt PoW");
}

QString ThemeManager::consensusSubText(bool mwebActive, double difficulty, int64_t targetSpacingSecs) const
{
    const QString mwebStr = mwebActive ? tr("MWEB Active") : tr("MWEB Ready");
    QString diffStr = (difficulty >= 1000.0)
        ? QString::number(difficulty, 'f', 0)
        : QString::number(difficulty, 'f', 4);
    double mins = static_cast<double>(targetSpacingSecs) / 60.0;
    return QString("%1 | Diff %2 | %3m Target")
        .arg(mwebStr)
        .arg(diffStr)
        .arg(QString::number(mins, 'f', 1));
}

QString ThemeManager::caseModeLabel() const
{
    switch (m_case) {
    case CaseMode::Upper: return tr("CAPS");
    case CaseMode::Title: return tr("Title");
    case CaseMode::Lower: return tr("small");
    }
    return tr("CAPS");
}

QPalette ThemeManager::buildPalette() const
{
    const PaletteColors& c = colors();
    QPalette pal;
    pal.setColor(QPalette::Window, c.windowBg);
    pal.setColor(QPalette::WindowText, c.textPrimary);
    pal.setColor(QPalette::Base, c.inputBg);
    pal.setColor(QPalette::AlternateBase, c.tableAltBg);
    pal.setColor(QPalette::ToolTipBase, c.cardBg);
    pal.setColor(QPalette::ToolTipText, c.textPrimary);
    pal.setColor(QPalette::Text, c.textPrimary);
    pal.setColor(QPalette::Button, c.cardBg);
    pal.setColor(QPalette::ButtonText, c.textPrimary);
    pal.setColor(QPalette::BrightText, c.accent);
    pal.setColor(QPalette::Link, c.accentSecondary);
    pal.setColor(QPalette::Highlight, c.accentSecondary);
    pal.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    pal.setColor(QPalette::Disabled, QPalette::Text, c.textMuted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, c.textMuted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, c.textMuted);
    return pal;
}

QString ThemeManager::buildStyleSheet() const
{
    const PaletteColors& c = colors();
    const QString sidebarActiveText = "#FFFFFF";
    const QString qss = QString(
        "QMainWindow, QDialog { background-color: %1; color: %2; }\n"
        "QWidget#centralContainer { background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 %1, stop:1 %3); color: %2; }\n"
        "QLabel { color: %2; background: transparent; }\n"
        "QLabel#mutedLabel, QLabel[muted=\"true\"] { color: %4; }\n"
        "QMenuBar { background-color: %5; color: %2; border-bottom: 1px solid %6; padding: 3px 8px; }\n"
        "QMenuBar::item { background: transparent; padding: 5px 11px; border-radius: 5px; color: %7; }\n"
        "QMenuBar::item:selected { background-color: %8; color: %2; }\n"
        "QMenu { background-color: %9; color: %2; border: 1px solid %6; padding: 4px; }\n"
        "QMenu::item { padding: 6px 22px 6px 14px; border-radius: 4px; }\n"
        "QMenu::item:selected { background-color: %10; color: #FFFFFF; }\n"
        "QMenu::separator { height: 1px; background: %6; margin: 4px 8px; }\n"
        "QFrame#sidebarFrame { background-color: %5; border-right: 1px solid %6; }\n"
        "QLabel#sidebarSectionLabel { color: %4; font-size: 10px; font-weight: bold; letter-spacing: 1px; padding: 8px 12px 3px 12px; }\n"
        "QPushButton[navButton=\"true\"] { text-align: left; padding: 8px 12px; margin: 1px 8px; border: 1px solid transparent; border-radius: 8px; background: transparent; color: %7; font-size: 13px; font-weight: 500; }\n"
        "QPushButton[navButton=\"true\"]:hover { background-color: %8; color: %2; }\n"
        "QPushButton[navButton=\"true\"]:checked { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %11, stop:1 %12); color: %13; border: 1px solid %10; font-weight: 600; }\n"
        "QFrame[card=\"true\"] { background-color: %9; border: 1px solid %6; border-radius: 10px; }\n"
        "QFrame#nodeOnlineCard { background-color: %14; border: 1px solid %15; border-radius: 10px; }\n"
        "QFrame#nodeOfflineCard { background-color: %16; border: 1px solid %17; border-radius: 10px; }\n"
        "QFrame#walletSummaryBar { background-color: %9; border: 1px solid %6; border-radius: 10px; }\n"
        "QPushButton { background-color: %18; color: %2; border: 1px solid %19; border-radius: 6px; padding: 6px 13px; font-weight: 500; }\n"
        "QPushButton:hover { border-color: %10; background-color: %8; }\n"
        "QPushButton:pressed { background-color: %12; color: #FFFFFF; }\n"
        "QPushButton:disabled { color: %4; border-color: %6; }\n"
        "QPushButton[primary=\"true\"] { background-color: %10; color: #FFFFFF; border: 1px solid %10; font-weight: 600; }\n"
        "QPushButton[primary=\"true\"]:hover { background-color: %11; }\n"
        "QPushButton[pillToggle=\"true\"] { border-radius: 11px; padding: 3px 10px; font-size: 11px; font-weight: 600; }\n"
        "QLineEdit, QPlainTextEdit, QTextEdit, QSpinBox, QDoubleSpinBox, QComboBox, QAbstractSpinBox, QDateTimeEdit { background-color: %20; color: %2; border: 1px solid %19; border-radius: 6px; padding: 5px 8px; selection-background-color: %10; selection-color: #FFFFFF; }\n"
        "QLineEdit:focus, QComboBox:focus, QSpinBox:focus, QTextEdit:focus { border-color: %10; }\n"
        "QComboBox::drop-down { border: none; width: 20px; }\n"
        "QComboBox QAbstractItemView { background-color: %9; color: %2; border: 1px solid %6; selection-background-color: %10; }\n"
        "QTableView, QTreeView, QListView { background-color: %20; alternate-background-color: %21; color: %2; border: 1px solid %6; border-radius: 8px; gridline-color: %6; selection-background-color: %10; selection-color: #FFFFFF; }\n"
        "QHeaderView::section { background-color: %18; color: %7; border: none; border-bottom: 1px solid %6; border-right: 1px solid %6; padding: 6px 8px; font-weight: 600; font-size: 12px; }\n"
        "QTabWidget::pane { background-color: %9; border: 1px solid %6; border-radius: 8px; padding: 4px; }\n"
        "QTabBar::tab { background-color: %18; color: %7; border: 1px solid %6; padding: 6px 14px; margin-right: 4px; border-top-left-radius: 6px; border-top-right-radius: 6px; }\n"
        "QTabBar::tab:selected { background-color: %10; color: #FFFFFF; border-color: %10; font-weight: 600; }\n"
        "QGroupBox { border: 1px solid %6; border-radius: 8px; margin-top: 12px; padding-top: 10px; font-weight: 600; color: %2; }\n"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; color: %7; }\n"
        "QCheckBox, QRadioButton { color: %2; spacing: 6px; }\n"
        "QStatusBar { background-color: %22; color: %7; border-top: 1px solid %6; padding: 2px 8px; }\n"
        "QProgressBar { background-color: %20; color: %2; border: 1px solid %19; border-radius: 6px; text-align: center; height: 16px; }\n"
        "QProgressBar::chunk { background-color: %23; border-radius: 5px; }\n"
        "QScrollArea { border: none; background: transparent; }\n"
        "QScrollBar:vertical { background: %20; width: 10px; border-radius: 5px; }\n"
        "QScrollBar::handle:vertical { background: %19; min-height: 24px; border-radius: 5px; }\n"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }\n"
        "QScrollBar:horizontal { background: %20; height: 10px; border-radius: 5px; }\n"
        "QScrollBar::handle:horizontal { background: %19; min-width: 24px; border-radius: 5px; }\n"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0px; }\n"
        "QPlainTextEdit#liveNodeLogView { background-color: %24; color: %25; border: 1px solid %6; border-radius: 8px; font-family: Consolas, 'Courier New', monospace; font-size: 11px; }\n"
    )
    .arg(c.windowBg.name())            // %1
    .arg(c.textPrimary.name())         // %2
    .arg(c.windowBgAlt.name())         // %3
    .arg(c.textMuted.name())           // %4
    .arg(c.sidebarBg.name())           // %5
    .arg(c.sidebarBorder.name())       // %6
    .arg(c.textSecondary.name())       // %7
    .arg(c.sidebarHover.name())        // %8
    .arg(c.cardBg.name())              // %9
    .arg(c.accentSecondary.name())     // %10
    .arg(c.sidebarActiveTop.name())    // %11
    .arg(c.sidebarActiveBottom.name()) // %12
    .arg(sidebarActiveText)            // %13
    .arg(c.statusOnlineBg.name())      // %14
    .arg(c.statusOnlineBorder.name())  // %15
    .arg(c.statusOfflineBg.name())     // %16
    .arg(c.statusOfflineBorder.name()) // %17
    .arg(c.cardSubBg.name())           // %18
    .arg(c.inputBorder.name())         // %19
    .arg(c.inputBg.name())             // %20
    .arg(c.tableAltBg.name())          // %21
    .arg(c.statusBarBg.name())         // %22
    .arg(c.positive.name())            // %23
    .arg(c.logBg.name())               // %24
    .arg(c.logText.name());            // %25
    return qss;
}

void ThemeManager::applyTheme(QApplication* app) const
{
    QApplication* target = app ? app : qApp;
    if (!target) return;
    target->setPalette(buildPalette());
    target->setStyleSheet(buildStyleSheet());
}

QIcon ThemeManager::themedIcon(const QString& resourcePath) const
{
    QImage img(resourcePath);
    if (img.isNull()) {
        return QIcon(resourcePath);
    }
    if (!isMostlyMonochrome(img)) {
        return QIcon(QPixmap::fromImage(img));
    }
    return tintedIcon(resourcePath, colors().textSecondary);
}

QIcon ThemeManager::tintedIcon(const QString& resourcePath, const QColor& color) const
{
    QImage img(resourcePath);
    if (img.isNull()) {
        return QIcon(resourcePath);
    }
    img = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int alpha = qAlpha(line[x]);
            if (alpha > 0) {
                line[x] = qRgba(color.red(), color.green(), color.blue(), alpha);
            }
        }
    }
    return QIcon(QPixmap::fromImage(img));
}

QIcon ThemeManager::recolorIconIfMonochrome(const QIcon& icon, const QColor& color) const
{
    if (icon.isNull()) return icon;
    QIcon out;
    for (const QSize& sz : icon.availableSizes()) {
        QImage img = icon.pixmap(sz).toImage();
        if (img.isNull()) continue;
        if (!isMostlyMonochrome(img)) {
            out.addPixmap(QPixmap::fromImage(img));
            continue;
        }
        img = img.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < img.height(); ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                const int alpha = qAlpha(line[x]);
                if (alpha > 0) {
                    line[x] = qRgba(color.red(), color.green(), color.blue(), alpha);
                }
            }
        }
        out.addPixmap(QPixmap::fromImage(img));
    }
    return out.availableSizes().isEmpty() ? icon : out;
}

QIcon ThemeManager::vectorIcon(VectorIcon kind, const QColor& color, int sizePx) const
{
    const QColor fg = color.isValid() ? color : colors().textSecondary;
    QPixmap pm(sizePx * 2, sizePx * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(2.0, 2.0);
    const qreal w = sizePx;
    const qreal h = sizePx;
    QPen pen(fg, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (kind) {
    case VectorIcon::Overview: {
        p.drawLine(3, 14, 3, 9);
        p.drawLine(8, 14, 8, 5);
        p.drawLine(13, 14, 13, 7);
        break;
    }
    case VectorIcon::Peers: {
        p.drawEllipse(QPointF(w * 0.5, h * 0.5), w * 0.36, h * 0.36);
        p.drawEllipse(QPointF(w * 0.5, h * 0.5), w * 0.16, h * 0.36);
        p.drawLine(QPointF(w * 0.14, h * 0.5), QPointF(w * 0.86, h * 0.5));
        break;
    }
    case VectorIcon::Explorer: {
        // Hexagon cube / block outline
        QPolygonF hex;
        const qreal cx = w * 0.5, cy = h * 0.5, r = w * 0.38;
        hex << QPointF(cx, cy - r) << QPointF(cx + r * 0.86, cy - r * 0.5)
            << QPointF(cx + r * 0.86, cy + r * 0.5) << QPointF(cx, cy + r)
            << QPointF(cx - r * 0.86, cy + r * 0.5) << QPointF(cx - r * 0.86, cy - r * 0.5);
        p.drawPolygon(hex);
        p.drawLine(QPointF(cx, cy), QPointF(cx, cy + r));
        p.drawLine(QPointF(cx, cy), QPointF(cx + r * 0.86, cy - r * 0.5));
        p.drawLine(QPointF(cx, cy), QPointF(cx - r * 0.86, cy - r * 0.5));
        break;
    }
    case VectorIcon::Settings: {
        p.drawEllipse(QPointF(w * 0.5, h * 0.5), w * 0.18, h * 0.18);
        p.drawEllipse(QPointF(w * 0.5, h * 0.5), w * 0.35, h * 0.35);
        break;
    }
    case VectorIcon::Console: {
        p.drawRoundedRect(QRectF(2.5, 3.5, w - 5.0, h - 7.0), 2.5, 2.5);
        p.drawLine(QPointF(5.5, 7.0), QPointF(8.0, 9.2));
        p.drawLine(QPointF(8.0, 9.2), QPointF(5.5, 11.4));
        p.drawLine(QPointF(9.5, 11.4), QPointF(12.5, 11.4));
        break;
    }
    case VectorIcon::Send: {
        p.drawLine(QPointF(3.5, h * 0.5), QPointF(w - 3.5, h * 0.5));
        p.drawLine(QPointF(w - 7.5, h * 0.5 - 4.0), QPointF(w - 3.5, h * 0.5));
        p.drawLine(QPointF(w - 7.5, h * 0.5 + 4.0), QPointF(w - 3.5, h * 0.5));
        break;
    }
    case VectorIcon::Receive: {
        p.drawLine(QPointF(w * 0.5, 3.0), QPointF(w * 0.5, h - 5.5));
        p.drawLine(QPointF(w * 0.5 - 3.5, h - 9.0), QPointF(w * 0.5, h - 5.5));
        p.drawLine(QPointF(w * 0.5 + 3.5, h - 9.0), QPointF(w * 0.5, h - 5.5));
        p.drawLine(QPointF(4.0, h - 3.0), QPointF(w - 4.0, h - 3.0));
        break;
    }
    case VectorIcon::Transactions: {
        p.drawLine(QPointF(3.5, 5.5), QPointF(w - 3.5, 5.5));
        p.drawLine(QPointF(3.5, 9.5), QPointF(w - 3.5, 9.5));
        p.drawLine(QPointF(3.5, 13.5), QPointF(w - 6.5, 13.5));
        break;
    }
    case VectorIcon::Sun: {
        p.drawEllipse(QPointF(w * 0.5, h * 0.5), w * 0.2, h * 0.2);
        p.drawLine(QPointF(w * 0.5, 2.0), QPointF(w * 0.5, 4.0));
        p.drawLine(QPointF(w * 0.5, h - 4.0), QPointF(w * 0.5, h - 2.0));
        p.drawLine(QPointF(2.0, h * 0.5), QPointF(4.0, h * 0.5));
        p.drawLine(QPointF(w - 4.0, h * 0.5), QPointF(w - 2.0, h * 0.5));
        break;
    }
    case VectorIcon::Moon: {
        QPainterPath path;
        path.addEllipse(QPointF(w * 0.52, h * 0.5), w * 0.32, h * 0.32);
        QPainterPath cut;
        cut.addEllipse(QPointF(w * 0.68, h * 0.38), w * 0.26, h * 0.26);
        p.drawPath(path.subtracted(cut));
        break;
    }
    case VectorIcon::Power: {
        p.drawArc(QRectF(3.5, 3.5, w - 7.0, h - 7.0), 125 * 16, 290 * 16);
        p.drawLine(QPointF(w * 0.5, 2.5), QPointF(w * 0.5, h * 0.5));
        break;
    }
    case VectorIcon::Cpu:
    case VectorIcon::Gpu: {
        p.drawRoundedRect(QRectF(4.0, 4.0, w - 8.0, h - 8.0), 1.5, 1.5);
        p.drawRect(QRectF(6.5, 6.5, w - 13.0, h - 13.0));
        p.drawLine(QPointF(6.5, 2.0), QPointF(6.5, 4.0));
        p.drawLine(QPointF(w - 6.5, 2.0), QPointF(w - 6.5, 4.0));
        p.drawLine(QPointF(6.5, h - 4.0), QPointF(6.5, h - 2.0));
        p.drawLine(QPointF(w - 6.5, h - 4.0), QPointF(w - 6.5, h - 2.0));
        break;
    }
    case VectorIcon::Wallet: {
        p.drawRoundedRect(QRectF(2.5, 4.5, w - 5.0, h - 9.0), 2.0, 2.0);
        p.drawLine(QPointF(w - 6.0, h * 0.5), QPointF(w - 2.5, h * 0.5));
        break;
    }
    }
    return QIcon(pm);
}
