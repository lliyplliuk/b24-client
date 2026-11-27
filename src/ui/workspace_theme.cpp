#include "ui/workspace_theme.h"

#include "ui/theme.h"

#include <utility>

namespace bx::workspace {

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
        QPushButton#chatViewSelector { text-align: left; }
        QSplitter#chatDirectorySplitter::handle:hover { background: @splitterHover@; }
        QWidget#conversationHeader { background: @surface@; border-bottom: 1px solid @borderSoft@; }
        QLabel#conversationTitle { color: @ink@; font-size: 18px; font-weight: 650; }
        QWidget#conversationSearch { background: @searchBar@; border-bottom: 1px solid @borderSoft@; }
        QFrame#chatComposer { background: @surface@; border-top: 1px solid @borderComposer@; }
        QPlainTextEdit#chatEditor { background: @surface@; padding: 4px 5px;
                                   border: 1px solid transparent; border-radius: @rControl@px;
                                   selection-background-color: @accent@;
                                   selection-color: @surface@; }
        QPlainTextEdit#chatEditor:focus { border-color: @borderFocus@; }
        QWidget#reading, QWidget#taskDetail { background: @surface@; }
        QWidget[role="card"] { background: @surface@; border: 1px solid @border@; border-radius: @rPanel@px; }
        QWidget[role="kanbanColumn"] { background: @kanbanColumn@; border-radius: @rPanel@px; }
        QWidget[role="feed"] { background: @surface@; }
        QListView[role="list"], QListWidget[role="list"], QTableView[role="list"] { background: transparent; color: @ink@; border: 0; }
        QLabel { color: @ink@; }
        QLabel#pageTitle { font-size: 22px; font-weight: 650; }
        QLabel#sectionTitle { font-size: 18px; font-weight: 650; }
        QLabel#columnTitle { font-weight: 650; }
        QLabel#quiet, QLabel#status { color: @muted@; font-size: 14px; }
        QLabel[role="empty"] { color: @muted@; }
        QLabel[role="badge"] { color: @badgeInk@; background: @badge@; border-radius: @rBadge@px; font-size: 14px; }
        QLabel[role="badge"][tone="alert"] { color: @onDanger@; background: @danger@; font-size: 12px; font-weight: 700; }
        QPushButton { color: @buttonInk@; background: @button@; border: 1px solid @buttonBorder@; border-radius: @rControl@px; padding: 6px 12px; font-weight: 600; }
        QPushButton:hover { background: @buttonHover@; }
        QPushButton:focus { border-color: @accent@; }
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
    return theme::expand(std::move(sheet));
}

} // namespace bx::workspace
