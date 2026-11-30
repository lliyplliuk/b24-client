#include "ui/workspace_theme.h"

#include "ui/theme.h"

#include "ui/glyphs.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>

#include <utility>

namespace bx::workspace {

namespace {

constexpr int glyphImagePixels = 12;

// A style sheet can only draw an image from a file, so a Glyph painted in a token color is written
// once to a temporary folder that lives as long as the application ("name.png" and "name@2x.png").
QString glyphImage(ui::Glyph glyph, const QColor &color, bool flipped = false)
{
    static const QTemporaryDir dir;
    const auto base = QStringLiteral("%1-%2-%3").arg(static_cast<int>(glyph)).arg(color.name().mid(1)).arg(flipped ? 1 : 0);
    const auto path = dir.filePath(base + QStringLiteral(".png"));
    if (!QFile::exists(path)) {
        for (const int scale : {1, 2}) {
            const int size = glyphImagePixels * scale;
            QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            ui::paintGlyph(painter, glyph, QRectF(0, 0, size, size), color);
            painter.end();
            if (flipped)
                image = image.mirrored(false, true);
            const auto file = dir.filePath(base + (scale == 1 ? QString() : QStringLiteral("@2x")) + QStringLiteral(".png"));
            if (!image.save(file))
                qWarning("Cannot write the style sheet image %s", qPrintable(file));
        }
    }
    return path;
}

} // namespace

QString styleSheet()
{
    auto sheet = QStringLiteral(R"(
        QMainWindow, QWidget#workspace { background: @background@; color: @ink@; }
        QWidget#rail { background: @rail@; }
        QLabel#brand { color: @railBrandInk@; background: @railBrand@; border-radius: @rBrand@px;
                       font-size: 14px; font-weight: 700; }
        QLabel#mode { color: @railMuted@; font-size: 14px; }
        QLabel#mode[online="true"] { color: @railOnline@; }
        QListWidget, QPlainTextEdit { background: transparent; color: @ink@; border: 0; }
        QListWidget#sections { color: @railItemInk@; outline: 0; }
        QWidget#directory { background: @directory@; border-right: 1px solid @directoryBorder@; }
        QTabBar#projectScopeTabs::tab {
            color: @tabInk@; background: transparent; border: 1px solid transparent;
            min-width: 38px; padding: 6px 5px; margin: 0 2px 2px 0; border-radius: @rSmall@px;
            font-weight: 600;
        }
        QTabBar#projectScopeTabs::tab:hover { background: @tabHover@; }
        QTabBar#projectScopeTabs::tab:selected {
            color: @accent@; background: @tabSelected@; border-color: @tabSelectedBorder@;
        }
        QTabBar#projectScopeTabs::tab:focus { border-color: @accent@; }
        /* A field's text starts at its padding plus the Xxs line margin; the selector text, centered in a button
           that reserves room for the chevron, would sit Xxs to the right, so its left padding shrinks by Xxs. */
        QToolButton#chatViewSelector { font-weight: 400; padding-left: @fieldTextPad@px; }
        QSplitter#chatDirectorySplitter::handle:hover { background: @splitterHover@; }
        QWidget#conversationHeader { background: @surface@; border-bottom: 1px solid @borderSoft@; }
        QLabel#conversationTitle { color: @ink@; font-size: 18px; font-weight: 650; }
        QWidget#conversationSearch { background: @searchBar@; border-bottom: 1px solid @borderSoft@; }
        QFrame#chatComposer { background: @surface@; border-top: 1px solid @borderComposer@; }
        QPlainTextEdit#chatEditor { background: @surface@; padding: 4px 5px;
                                   border: 1px solid @inputBorder@; border-radius: @rControl@px;
                                   selection-background-color: @accent@;
                                   selection-color: @surface@; }
        QPlainTextEdit#chatEditor:focus { border-color: @accent@; }
        QWidget#reading, QWidget#taskDetail { background: @surface@; }
        QWidget[role="card"] { background: @surface@; border: 1px solid @border@; border-radius: @rPanel@px; }
        QWidget[role="kanbanColumn"] { background: @kanbanColumn@; border-radius: @rPanel@px; }
        QWidget[role="feed"] { background: @surface@; }
        QListView[role="list"], QListWidget[role="list"], QTableView[role="list"] { background: transparent; color: @ink@; border: 0; }
        QLabel { color: @ink@; }
        QLabel#pageTitle, QLabel[textRole="page"] { color: @ink@; font-size: 22px; font-weight: 650; }
        QLabel#sectionTitle, QLabel[textRole="title"] { color: @ink@; font-size: 18px; font-weight: 650; }
        QLabel#columnTitle { font-weight: 650; }
        QLabel#quiet, QLabel#status, QLabel[textRole="meta"] { color: @muted@; font-size: 14px; }
        QLabel[textRole="caption"] { color: @inkSoft@; font-size: 14px; font-weight: 600; }
        QLabel[textRole="error"] { color: @danger@; font-size: 14px; }
        QLabel[role="empty"] { color: @muted@; }
        QLabel[role="badge"] { color: @badgeInk@; background: @badge@; border-radius: @rBadge@px; font-size: 14px; }
        QLabel[role="badge"][tone="alert"] { color: @onDanger@; background: @danger@; font-size: 12px; font-weight: 700; }
        QPushButton, QToolButton[role="toolButton"] { color: @buttonInk@; background: @button@; border: 1px solid @buttonBorder@; border-radius: @rControl@px; padding: 6px @sM@px; font-weight: 600; }
        QToolButton[role="toolButton"] { padding: @sXs@px @sS@px; }
        QPushButton:hover, QToolButton[role="toolButton"]:hover { background: @buttonHover@; }
        QPushButton:focus, QToolButton[role="toolButton"]:focus { border-color: @accent@; }
        QDialogButtonBox { dialogbuttonbox-buttons-have-icons: 0; }
        QToolButton[role="toolButton"]:checked { color: @accent@; background: @tabSelected@; border-color: @tabSelectedBorder@; }
        QToolButton[role="toolButton"][popupMode="2"] { padding-right: @menuPad@px; }
        QPushButton::menu-indicator, QToolButton[role="toolButton"]::menu-indicator {
            image: url(@imgChevronDown@); width: @menuGlyph@px; height: @menuGlyph@px;
            subcontrol-origin: padding; subcontrol-position: right center; right: @sS@px; }
        QPushButton#primary::menu-indicator { image: url(@imgChevronDownOnAccent@); }
        QPushButton::menu-indicator:disabled, QToolButton[role="toolButton"]::menu-indicator:disabled { image: url(@imgChevronDownDisabled@); }
        QLineEdit, QAbstractSpinBox, QComboBox {
            color: @ink@; background: @surface@; border: 1px solid @inputBorder@;
            border-radius: @rControl@px; padding: @sXs@px @sS@px;
            selection-background-color: @accent@; selection-color: @onAccent@;
        }
        QLineEdit:focus, QAbstractSpinBox:focus, QComboBox:focus, QComboBox:on { border-color: @accent@; }
        QLineEdit:read-only { background: @directory@; }
        QLineEdit:disabled, QAbstractSpinBox:disabled, QComboBox:disabled {
            color: @disabledInk@; background: @disabled@; border-color: @disabledBorder@; }
        QAbstractSpinBox > QLineEdit, QComboBox > QLineEdit { background: transparent; border: 0; padding: 0; }
        QAbstractSpinBox { padding-right: @sL@px; }
        QCalendarWidget QSpinBox { padding: 0 @sL@px 0 0; }
        QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
            subcontrol-origin: border; width: @sL@px; border: 0; background: transparent; }
        QAbstractSpinBox::up-button { subcontrol-position: top right; }
        QAbstractSpinBox::down-button { subcontrol-position: bottom right; }
        QAbstractSpinBox::up-arrow { image: url(@imgChevronUp@); width: @menuGlyph@px; height: @menuGlyph@px; }
        QAbstractSpinBox::down-arrow { image: url(@imgChevronDown@); width: @menuGlyph@px; height: @menuGlyph@px; }
        QComboBox { padding-right: @sXl@px; }
        QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: right center; width: @sXl@px; border: 0; background: transparent; }
        QDateTimeEdit::drop-down { subcontrol-origin: padding; subcontrol-position: right center; width: @sL@px; border: 0; background: transparent; }
        QComboBox::down-arrow, QDateTimeEdit::down-arrow { image: url(@imgChevronDown@); width: @menuGlyph@px; height: @menuGlyph@px; }
        QComboBox QAbstractItemView { background: @surface@; color: @ink@; border: 1px solid @border@; outline: 0;
            selection-background-color: @selected@; selection-color: @ink@; }
        QCheckBox { color: @ink@; spacing: @sS@px; }
        QCheckBox:disabled { color: @disabledInk@; }
        QCheckBox::indicator { width: @sL@px; height: @sL@px; border: 1px solid @inputBorder@;
            border-radius: @rHandle@px; background: @surface@; }
        QCheckBox::indicator:checked { background: @accent@; border-color: @accent@; image: url(@imgCheck@); }
        QCheckBox::indicator:focus { border-color: @accent@; }
        QCheckBox::indicator:disabled { background: @disabled@; border-color: @disabledBorder@; }
        QHeaderView::section { color: @muted@; background: transparent; border: 0; border-bottom: 1px solid @border@;
            padding: @sXs@px @sS@px; font-size: 14px; font-weight: 600; }
        QMenu { background: @surface@; color: @ink@; border: 1px solid @border@; padding: @sXs@px; }
        QMenu::item { padding: @sXs@px @sL@px; background: transparent; }
        QMenu::item:selected { background: @selected@; color: @ink@; }
        QMenu::item:disabled { color: @disabledInk@; }
        QMenu::separator { height: 1px; background: @border@; margin: @sXs@px @sS@px; }
        QPushButton[role="iconButton"] { padding: 0; }
        QPushButton[role="segment"]:checked { color: @accent@; background: @tabSelected@; border-color: @tabSelectedBorder@; }
        QPushButton#primary { color: @onAccent@; background: @accent@; border-color: @accent@; }
        QPushButton#primary:hover { background: @accentHover@; }
        QPushButton#primary:focus { border-color: @accentFocus@; }
        QPushButton:disabled, QPushButton#primary:disabled { color: @disabledInk@; background: @disabled@; border-color: @disabledBorder@; }
        QScrollArea { background: transparent; border: 0; }
        QSplitter::handle { background: @border@; }
        QScrollBar:vertical { width: 9px; background: transparent; margin: 2px; }
        QScrollBar:horizontal { height: 9px; background: transparent; margin: 2px; }
        QScrollBar::handle { background: @scrollHandle@; border-radius: @rHandle@px; min-height: 24px; min-width: 24px; }
        QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
    )");
    const auto &colors = theme::palette();
    const std::pair<const char *, QString> images[] = {
        {"@imgChevronDown@", glyphImage(ui::Glyph::ChevronDown, colors.inkSoft)},
        {"@imgChevronUp@", glyphImage(ui::Glyph::ChevronDown, colors.inkSoft, true)},
        {"@imgChevronDownOnAccent@", glyphImage(ui::Glyph::ChevronDown, colors.onAccent)},
        {"@imgChevronDownDisabled@", glyphImage(ui::Glyph::ChevronDown, colors.iconDisabledInk)},
        {"@imgCheck@", glyphImage(ui::Glyph::Check, colors.onAccent)},
    };
    for (const auto &[token, path] : images)
        sheet.replace(QLatin1String(token), path);
    sheet.replace(QStringLiteral("@menuGlyph@"), QString::number(glyphImagePixels));
    sheet.replace(QStringLiteral("@fieldTextPad@"), QString::number(theme::space::S - theme::space::Xxs));
    sheet.replace(QStringLiteral("@menuPad@"), QString::number(theme::space::L + glyphImagePixels));
    return theme::expand(std::move(sheet));
}

} // namespace bx::workspace
