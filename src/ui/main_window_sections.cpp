#include "ui/main_window.h"

#include "ui/chat_panel.h"
#include "ui/message_files.h"
#include "ui/projects_panel.h"
#include "ui/section_rail_painter.h"
#include "ui/task_dialog_controls.h"
#include "ui/status_line.h"
#include "ui/workspace_message_previews.h"

#include <QListWidget>
#include <QStackedWidget>

namespace bx {

void MainWindow::buildSections(QWidget *parent)
{
    const ui::SectionContext context{m_backend, m_readOnly, parent, this};
    const auto &descriptors = m_registry.descriptors();
    for (int i = 0; i < descriptors.size(); ++i) {
        auto *section = descriptors.at(i).create(context);
        // A section lives exactly as long as its widget, so none of its connections outlive the panel.
        section->setParent(section->widget());
        m_sectionViews.append(section);
        m_stack->addWidget(section->widget());
        connectSection(i, section);
        applyRailState(i);
    }

    // The panels that predate sections still talk to each other and to the shell directly.
    m_chatPanel = qobject_cast<ChatPanel *>(sectionWidget(area::chats));
    m_projectsPanel = qobject_cast<ProjectsPanel *>(sectionWidget(area::projects));
    m_events = qobject_cast<NotificationsPanel *>(sectionWidget(area::notifications));
    // Any of the four may be absent from the registry; each tie below exists only with both ends.
    if (m_chatPanel) {
        connect(m_chatPanel, &ChatPanel::historyClosed, this, &MainWindow::historyClosed);
        // The calendar claims the target (CalendarSection::open); without the section nothing opens.
        connect(m_chatPanel, &ChatPanel::meetingRequested, this, [this](const QString &dialogId) {
            openNavTarget(NavTarget{QString(area::calendar), QStringLiteral("meeting"), dialogId, {}},
                          ui::Navigator::Context{m_chatPanel, {}});
        });
    }
    if (m_chatPanel && m_projectsPanel) {
        connect(m_chatPanel, &ChatPanel::dialogChanged, this, [this] { m_projectsPanel->cancelPendingMessageProject(); });
        connect(m_chatPanel, &ChatPanel::directoryEmpty, this, [this] { m_projectsPanel->closeTools(); });
    }
    if (m_projectsPanel) {
        connect(m_projectsPanel, &ProjectsPanel::writeStateChanged, this, &MainWindow::updateWriteAvailability);
        connect(m_projectsPanel, &ProjectsPanel::fileSaveRequested, this,
                [this](const MessageFile &file, QWidget *source) { m_messageFiles->saveMessageFile(file, source); });
    }
    if (m_events)
        connect(m_events, &NotificationsPanel::targetRequested, this,
                [this](const NotificationTarget &target) { openPortalTarget(target); });
}

void MainWindow::buildTasks()
{
    // A task card shows a task of the projects and its chat, so it exists only with both sections;
    // without it the shell opens no card and task links go to the browser.
    if (!m_chatPanel || !m_projectsPanel)
        return;
    m_tasks = std::make_unique<TaskCardController>(m_backend, m_chatPanel, m_projectsPanel,
        m_messagePreviews.get(), TaskCardController::Workspace{
            [this] { return writable(); }, [this] { return currentSectionIs(area::projects); },
            [this](const QUrl &url) { return m_avatars.object(url); },
            [this](const QUrl &url) { requestAvatar(url); },
            [this](QListWidget *list, bool links) { bindMessageFiles(list, links); },
            [this](const QString &href, QWidget *source) { openMessageLink(href, source); },
            [this](const QString &scope, const QString &kind) { pickFile(scope, kind); },
            [this](ui::ComposerSendController &sender, ui::ChatComposer *composer, const QString &scope) {
                sendFromComposer(sender, composer, scope);
            }, m_upload
        }, this);
}

void MainWindow::connectSection(int index, ui::Section *section)
{
    connect(section, &ui::Section::statusChanged, this, &MainWindow::setStatus);
    connect(section, &ui::Section::statusResolved, this, [this](const QString &text) {
        ui::clearStatusLabel(m_status, text);
    });
    connect(section, &ui::Section::avatarsRequested, this, &MainWindow::scheduleAvatars);
    connect(section, &ui::Section::avatarRowsChanged, this, &MainWindow::updateAvatarRows);
    connect(section, &ui::Section::refreshRequested, this, &MainWindow::onRefresh);
    connect(section, &ui::Section::taskRequested, this, &MainWindow::openTaskCard);
    connect(section, &ui::Section::linkRequested, this, &MainWindow::openMessageLink);
    connect(section, &ui::Section::railStateChanged, this, [this, index] { applyRailState(index); });
    connect(section, &ui::Section::showRequested, this, [this, index](bool refreshIfShown) {
        if (m_currentSection != index)
            m_sections->setCurrentRow(index);
        else if (refreshIfShown)
            refreshCurrentSection(false);
    });
}

ui::Section *MainWindow::currentSection() const
{
    return m_sectionViews.value(m_currentSection);
}

QWidget *MainWindow::sectionWidget(const QString &id) const
{
    const auto *section = m_sectionViews.value(m_registry.indexOf(id));
    return section ? section->widget() : nullptr;
}

bool MainWindow::currentSectionIs(const QString &id) const
{
    return m_currentSection == m_registry.indexOf(id);
}

QSet<QString> MainWindow::sectionAreas(int index) const
{
    const auto &descriptors = m_registry.descriptors();
    if (index < 0 || index >= descriptors.size())
        return {};
    return {descriptors.at(index).id};
}

void MainWindow::applyRailState(int index)
{
    const auto state = m_sectionViews.at(index)->railState();
    auto *item = m_sections->item(index);
    if (item->data(ui::SectionUnreadCount).toLongLong() != state.unreadCount) {
        item->setData(ui::SectionUnreadCount, state.unreadCount);
        emit railUnreadChanged(m_registry.descriptors().at(index).id, state.unreadCount);
    }
    if (item->data(ui::SectionRailLive).toBool() != state.live)
        item->setData(ui::SectionRailLive, state.live);
    if (item->data(ui::SectionRailSubtitle).toString() != state.subtitle)
        item->setData(ui::SectionRailSubtitle, state.subtitle);
    setRailStatus(index, state.detail);
}

qint64 MainWindow::railUnreadCount(const QString &sectionId) const
{
    const auto index = m_registry.indexOf(sectionId);
    const auto *item = index >= 0 ? m_sections->item(index) : nullptr;
    return item ? item->data(ui::SectionUnreadCount).toLongLong() : 0;
}

QString MainWindow::railTooltip(int row) const
{
    const auto text = m_sections->item(row)->text();
    const auto shortcut = ui::SectionRegistry::shortcut(row);
    return shortcut.isEmpty() ? text : QStringLiteral("%1 (%2)").arg(text, shortcut);
}

void MainWindow::setRailStatus(int row, const QString &detail)
{
    auto *item = m_sections->item(row);
    if (item->data(Qt::AccessibleDescriptionRole).toString() == detail)
        return;
    item->setData(Qt::AccessibleDescriptionRole, detail);
    const auto tooltip = railTooltip(row);
    item->setToolTip(detail.isEmpty() ? tooltip : tooltip + QStringLiteral(" · ") + detail);
}

bool MainWindow::sessionValid() const
{
    return !m_sessionRecovery || m_sessionRecovery->isHidden();
}

ChatPanel::Workspace MainWindow::chatWorkspace()
{
    return {
        [this] { return writable(); },
        [this] { return !m_upload.operation.isEmpty(); },
        [this] { return m_tasks && m_tasks->sendPending(); },
        [this] { return m_sessionRecovery && m_sessionRecovery->isHidden(); },
        [this] { return m_tasks ? m_tasks->card() : nullptr; },
        [this](const QWidget *active) { return m_tasks && m_tasks->readActiveTask(active); },
        [this](const QUrl &url) { return m_avatars.object(url); },
        [this](const QUrl &url) { requestAvatar(url); },
        [this](QListWidget *list) { bindMessageFiles(list, true); },
        [this](const QString &id, const QString &kind) { pickFile(id, kind); },
        [this](const QString &id, bool task) { return m_upload.pastedImagePending(id, task); },
        [this](ui::ComposerSendController &controller, ui::ChatComposer *composer, const QString &id) {
            sendFromComposer(controller, composer, id);
        },
        [this](const QString &href) { return messageLinkDestination(href); },
        m_messagePreviews.get(),
        m_messageFiles.get()
    };
}

ProjectsPanel::Workspace MainWindow::projectsWorkspace()
{
    return {
        [this] { return writable(); },
        [this] { return !m_tasks || m_tasks->clearTask(); },
        [this](const QUrl &url) { return m_avatars.object(url); }
    };
}

NotificationsPanel::Workspace MainWindow::notificationsWorkspace()
{
    return {
        [this] { return m_online; },
        [this] { return m_sessionRecovery->isHidden(); },
        [this](const QString &href) { return messageLinkDestination(href); },
        [this](const QUrl &url) { return m_linkResolvers.resolve(m_backend->portalOrigin(), url); },
        [this](QListWidget *list) { bindMessageFiles(list, true); }
    };
}

void MainWindow::refreshTaskCard()
{
    if (m_tasks)
        m_tasks->refresh();
}

} // namespace bx
