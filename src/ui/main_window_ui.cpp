#include "ui/main_window.h"
#include "ui/section_rail_painter.h"
#include "ui/task_dialog_controls.h"
#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/workspace_style.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace bx {

using workspace::label;

void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("Битрикс24"));
    setMinimumSize(720, 500);
    resize(1100, 710);
    setStyleSheet(workspace::styleSheet() + ui::editorStyles());

    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("workspace"));
    auto *layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *rail = new QWidget(central);
    rail->setObjectName(QStringLiteral("rail"));
    auto *nav = new QVBoxLayout(rail);
    nav->setContentsMargins(6, 14, 6, 10);  // side margins: railSideMargin below
    nav->setSpacing(13);
    auto *brand = label(QStringLiteral("B24"), "brand", rail);
    brand->setAccessibleName(QStringLiteral("Битрикс24"));
    brand->setAlignment(Qt::AlignCenter);
    brand->setFixedSize(37, 37);
    nav->addWidget(brand, 0, Qt::AlignHCenter);
    m_sections = new QListWidget(rail);
    m_sections->setObjectName(QStringLiteral("sections"));
    m_sections->setAccessibleName(QStringLiteral("Разделы"));
    m_sections->setFrameShape(QFrame::NoFrame);
    m_sections->setMouseTracking(true);
    m_sections->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sections->setTextElideMode(Qt::ElideNone);
    m_sections->setItemDelegate(new ui::SectionRailPainter(m_sections));
    for (const auto &section : m_registry.descriptors()) {
        auto *item = new QListWidgetItem(section.title, m_sections);
        item->setData(ui::SectionGlyph, int(section.icon));
        item->setData(ui::SectionRailCaption, section.railCaption.isEmpty() ? section.title : section.railCaption);
    }
    m_sections->setCurrentRow(0);
    {
        constexpr int railMinimumWidth = 94;
        constexpr int railSideMargin = 6;
        QStringList captions;
        for (int row = 0; row < m_sections->count(); ++row)
            captions << m_sections->item(row)->data(ui::SectionRailCaption).toString();
        rail->setFixedWidth(ui::SectionRailPainter::preferredItemWidth(captions, railMinimumWidth - 2 * railSideMargin)
            + 2 * railSideMargin);
    }
    nav->addWidget(m_sections, 1);
    m_mode = label(m_backend->isDemo() ? QStringLiteral("Демо") : QStringLiteral("Связь…"), "mode", rail);
    m_mode->setAlignment(Qt::AlignCenter);
    m_mode->setToolTip(ui::plainTooltip(m_backend->displayName()));
    nav->addWidget(m_mode);
    rail->setStyleSheet(theme::expand(QStringLiteral(R"(
        QPushButton[railAction="true"] {
            color: @railActionInk@; background: @railAction@; border: 1px solid @railActionBorder@;
            border-radius: @rControl@px; padding: 5px 3px; font-size: 14px;
        }
        QPushButton[railAction="true"]:hover { background: @railActionHover@; }
        QPushButton[railAction="true"]:focus { border-color: @railActionFocus@; }
        QPushButton[railAction="true"]:pressed { background: @railActionPressed@; }
    )")));
    auto *profile = ui::button(QStringLiteral("Настройки"), QStringLiteral("Настройки"), rail);
    profile->setProperty("railAction", true);
    profile->setToolTip(QStringLiteral("Настройки"));
    connect(profile, &QPushButton::clicked, this, &MainWindow::showProfileSettings);
    nav->addWidget(profile);
    m_logout = ui::button(QStringLiteral("Выйти"), QStringLiteral("Выйти из аккаунта"), rail);
    m_logout->setObjectName(QStringLiteral("logoutButton"));
    m_logout->setProperty("railAction", true);
    m_logout->setToolTip(QStringLiteral("Выйти из аккаунта"));
    connect(m_logout, &QPushButton::clicked, this, &MainWindow::logoutRequested);
    nav->addWidget(m_logout);
    setLogoutAvailable(false);
    layout->addWidget(rail);

    auto *content = new QWidget(central);
    auto *main = new QVBoxLayout(content);
    main->setContentsMargins(0, 0, 0, 0);
    main->setSpacing(0);
    m_stack = new QStackedWidget(content);
    buildSections(m_stack);
    main->addWidget(m_stack, 1);
    m_sessionRecovery = new QWidget(content);
    auto *recovery = new QHBoxLayout(m_sessionRecovery);
    recovery->setContentsMargins(15, 5, 15, 5);
    recovery->addWidget(label(QStringLiteral("Вход в портал истёк"), "status", m_sessionRecovery), 1);
    auto *renew = ui::button(QStringLiteral("Обновить вход"),
                            QStringLiteral("Восстановить подключение к порталу"), m_sessionRecovery);
    recovery->addWidget(renew);
    connect(renew, &QPushButton::clicked, this, &MainWindow::sessionRecoveryRequested);
    m_sessionRecovery->hide();
    main->addWidget(m_sessionRecovery);
    m_status = label(QString(), "status", content);
    m_status->setContentsMargins(15, 7, 15, 7);
    m_status->setAccessibleName(QStringLiteral("Состояние"));
    m_status->hide();
    main->addWidget(m_status);
    layout->addWidget(content, 1);
    setCentralWidget(central);

    auto *refresh = new QAction(this);
    refresh->setShortcut(QKeySequence(Qt::Key_F5));
    connect(refresh, &QAction::triggered, this, &MainWindow::onRefresh);
    addAction(refresh);
    for (int i = 0; i < m_sections->count(); ++i) {
        m_sections->item(i)->setToolTip(railTooltip(i));
        const auto shortcut = ui::SectionRegistry::shortcut(i);
        if (shortcut.isEmpty())
            continue;
        auto *action = new QAction(this);
        action->setShortcut(QKeySequence(shortcut));
        connect(action, &QAction::triggered, this, [this, i] { m_sections->setCurrentRow(i); });
        addAction(action);
    }
}

} // namespace bx
