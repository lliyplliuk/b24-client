#include "ui/main_window.h"
#include "app/autostart.h"
#include "ui/chat_panel.h"
#include "ui/workspace_message_previews.h"
#include "ui/projects_panel.h"
#include "ui/message_files.h"
#include "ui/preview_disk_cache.h"
#include "ui/chat_widgets.h"
#include "ui/task_dialogs.h"
#include "ui/status_line.h"
#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/widget_role.h"
#include "ui/workspace_directory.h"
#include "ui/workspace_presentation.h"
#include "ui/workspace_style.h"
#include "core/notification_targets.h"
#include "core/notification_targets.h"
#include "core/operations.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPushButton>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <memory>
#include <utility>

namespace bx {

using workspace::label;

MainWindow::MainWindow(Backend *backend, const ui::SectionRegistry &sections, bool readOnly, QWidget *parent,
                       PublicLinkRequest publicLinkRequest)
    : QMainWindow(parent), m_backend(backend), m_readOnly(readOnly), m_online(backend->isDemo()), m_registry(sections.availableFor(*backend))
{
    // The old entries of the cache of the previews are cleaned up in the background: the
    // interface is not blocked.
    ui::PreviewDiskCache::cleanupInBackground();
    // The rail opens on the first section; the backend learns it before the panels make requests.
    m_backend->setVisibleAreas(sectionAreas(0));
    // The rows and the visible pass are touched only when the media really changed:
    // a new preview size or a new failure. A repeated decode of a preview that left the
    // raster cache must not restart the pass, otherwise the chat spins on its own.
    m_messageFiles = std::make_unique<ui::MessageFiles>(backend, [this](bool mediaChanged) {
        if (!mediaChanged)
            return;
        m_messagePreviews->refreshChatMediaRows();
        scheduleAvatars();
    }, [this](QWidget *parent, const QString &error) {
        if (!m_tasks || !m_tasks->showFileStatus(parent, error))
            setStatus(error);
    }, [this](QWidget *parent, const ui::StatusMessage &status) {
        if (m_tasks)
            m_tasks->showFileStatus(parent, status.text, status.loading, status.notice);
        setStatus(status.text, status.loading, status.notice);
    }, readOnly);
    m_messagePreviews = std::make_unique<WorkspaceMessagePreviews>(backend, m_messageFiles.get(),
        std::move(publicLinkRequest), WorkspaceMessagePreviews::Workspace{
            [this] { return m_chatPanel ? m_chatPanel->history() : nullptr; },
            [this] { return m_chatPanel ? m_chatPanel->currentDialog() : QString(); },
            [this] { return m_chatPanel ? m_chatPanel->linkedTaskId() : QString(); },
            [this] { return m_tasks ? m_tasks->card() : nullptr; }, [this] { return m_events; },
            [this] { return m_online; }, [this] { return !m_sessionRecovery->isHidden(); },
            [this](const QUrl &url) { requestAvatar(url); }, [this](const QUrl &url) { return m_avatars.object(url); },
            [this] { scheduleAvatars(); }
        }, this);
    buildUi();

    connect(m_sections, &QListWidget::currentRowChanged, this, &MainWindow::onSectionChanged);
    connect(m_backend, &Backend::failed, this, &MainWindow::onFailed);
    connect(m_backend, &Backend::connectionChanged, this, &MainWindow::onConnectionChanged);
    connect(m_backend, &Backend::showDismissedChatsChanged, this, &MainWindow::reloadChatVisibilityPreference);
    m_accountScope = m_backend->settingsScope();
    const auto loadComposerDefault = [this] {
        if (!m_accountScope.isEmpty() && !m_backend->isDemo())
            m_backend->requestNotificationSettings();
    };
    connect(m_backend, &Backend::accountScopeChanged, this, [this, loadComposerDefault] {
        const auto scope = m_backend->settingsScope();
        if (scope != m_accountScope) {
            const bool previousAccount = !m_accountScope.isEmpty();
            if (previousAccount) {
                m_messageFiles->imagePreviews().clear();
                m_upload = {};
                if (m_tasks)
                    m_tasks->resetAccount();
            }
            for (auto *section : std::as_const(m_sectionViews))
                section->resetAccount(previousAccount);
            if (previousAccount) {
                setStatus({});
                updateWriteAvailability();
            }
            m_accountScope = scope;
            loadComposerDefault();
        }
        if (m_chatPanel)
            m_chatPanel->restoreFilterForOrigin();
        reloadChatVisibilityPreference();
        for (auto *section : std::as_const(m_sectionViews))
            section->accountScopeChanged();
    });

    buildTasks();
    buildNavigation();   // after the task card: a target is handled only by a widget that exists
    if (m_tasks) {
        connect(m_tasks.get(), &TaskCardController::statusChanged, this, &MainWindow::setStatus);
        connect(m_tasks.get(), &TaskCardController::writeStateChanged, this, &MainWindow::updateWriteAvailability);
        connect(m_tasks.get(), &TaskCardController::avatarsRequested, this, &MainWindow::scheduleAvatars);
        connect(m_tasks.get(), &TaskCardController::avatarRowsChanged, this, &MainWindow::updateAvatarRows);
        connect(m_tasks.get(), &TaskCardController::historyClosed, this, &MainWindow::historyClosed);
    }
    connect(m_backend, &Backend::fileUploaded, this, [this](const QString &scope, const QString &kind) {
        if (kind != QStringLiteral("chat") || m_upload.operation != operationKey(OperationKind::UploadChat, scope))
            return;
        const auto upload = std::exchange(m_upload, {});
        if (m_chatPanel) {
            m_chatPanel->fileUploaded(scope, QStringLiteral("Файл загружен: %1").arg(upload.name), upload.pastedImage);
            m_chatPanel->updateComposers();
        }
        updateWriteAvailability();
    });
    updateWriteAvailability();

    connect(m_backend, &Backend::avatarLoaded, this, &MainWindow::onAvatarLoaded);
    connect(m_backend, &Backend::personLoaded, this, [this](const Person &person) {
        if (!m_personDialog || m_personId != person.id)
            return;
        const auto name = person.name.simplified();
        m_personName->setText(name.isEmpty() ? QStringLiteral("Профиль сотрудника") : name);
        ui::setLoadingIndicator(m_personName, false);
        m_personPosition->setText(person.position.simplified());
        m_personPosition->setVisible(!person.position.trimmed().isEmpty());
        m_personAvatar->setTitle(name);
        m_personAvatarUrl = person.avatarUrl;
        updateAvatarRows();
        scheduleAvatars();
    });
    m_messagePreviews->connectBackend();

    loadComposerDefault();
    reloadChatVisibilityPreference();
    if (m_chatPanel)
        m_chatPanel->updateComposers();
    refreshCurrentSection();
    if (m_chatPanel)
        m_chatPanel->updateChatUnreadBadges();
    QTimer::singleShot(0, this, [this] {
        for (auto *section : std::as_const(m_sectionViews))
            section->started();
    });
}

MainWindow::~MainWindow()
{
    // Sections follow the backend and the application; drop them before the rail and panels go.
    qDeleteAll(std::exchange(m_sectionViews, {}));
}

void MainWindow::setLogoutAvailable(bool available)
{
    m_logout->setEnabled(available);
    m_logout->setVisible(available);
}

void MainWindow::setSessionRecoveryAvailable(bool available)
{
    const bool recovering = !m_sessionRecovery->isHidden();
    m_sessionRecovery->setVisible(available);
    for (auto *section : std::as_const(m_sectionViews))
        section->sessionRecoveryChanged(available, recovering);
    if (recovering && !available)
        retryFailedAvatars();
}

void MainWindow::showProfileSettings()
{
    if (!m_profileSettings) {
        m_profileSettings = new QDialog(this);
        m_profileSettings->setProperty("workspaceDialog", true);
        m_profileSettings->setWindowTitle(QStringLiteral("Настройки"));
        auto *layout = new QVBoxLayout(m_profileSettings);
        layout->setContentsMargins(theme::space::Xl, theme::space::L, theme::space::Xl, theme::space::L);
        layout->setSpacing(theme::space::S);
        const auto groupTitle = [this, layout](const QString &text, const char *name, bool separated) {
            if (separated)
                layout->addSpacing(theme::space::L);
            auto *title = label(text, name, m_profileSettings);
            title->setAccessibleName(text);
            theme::setTextRole(title, theme::TextRole::Title);
            layout->addWidget(title);
        };
        groupTitle(QStringLiteral("Чаты"), "settingsGroupChats", false);
        const auto text = QStringLiteral("Показывать чаты с уволенными сотрудниками");
        m_dismissedChatsCheck = new QCheckBox(text, m_profileSettings);
        m_dismissedChatsCheck->setAccessibleName(text);
        layout->addWidget(m_dismissedChatsCheck);
        m_chatSettingsAccountHint = label(QStringLiteral("Настройка станет доступна после загрузки профиля."),
                                          "quiet", m_profileSettings);
        layout->addWidget(m_chatSettingsAccountHint);
        connect(m_dismissedChatsCheck, &QCheckBox::toggled, m_backend, &Backend::setShowDismissedChats);
        auto *sendLabel = new QLabel(QStringLiteral("Отправка"), m_profileSettings);
        auto *sendKey = new QComboBox(m_profileSettings);
        sendLabel->setBuddy(sendKey);
        sendKey->setAccessibleName(sendLabel->text());
        const auto portalSendText = [backend = m_backend] {
            return QStringLiteral("Как на портале (%1)")
                .arg(backend->portalSendByEnter() ? QStringLiteral("Enter") : QStringLiteral("Ctrl+Enter"));
        };
        sendKey->addItem(portalSendText());
        connect(m_backend, &Backend::portalSendByEnterChanged, sendKey,
                [sendKey, portalSendText] { sendKey->setItemText(0, portalSendText()); });
        sendKey->addItem(QStringLiteral("Enter"), true);
        sendKey->addItem(QStringLiteral("Ctrl+Enter"), false);
        const auto local = chatPreferences().value(composerSendByEnterKey);
        if (local.isValid())
            sendKey->setCurrentIndex(sendKey->findData(local.toBool()));
        connect(sendKey, &QComboBox::currentIndexChanged, sendKey, [sendKey] {
            const auto value = sendKey->currentData();
            if (value.isValid())
                chatPreferences().setValue(composerSendByEnterKey, value);
            else
                chatPreferences().remove(composerSendByEnterKey);
        });
        auto *sendRow = new QHBoxLayout;
        sendRow->addWidget(sendLabel);
        sendRow->addWidget(sendKey, 1);
        layout->addLayout(sendRow);
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
        groupTitle(QStringLiteral("Система"), "settingsGroupSystem", true);
        m_autostartCheck = new QCheckBox(QStringLiteral("Запускать при входе в систему"), m_profileSettings);
        layout->addWidget(m_autostartCheck);
        connect(m_autostartCheck, &QCheckBox::clicked, this, [this](bool enabled) {
            if (!autostart::setEnabled(enabled)) {
                m_autostartCheck->setChecked(autostart::isEnabled());
                setStatus(QStringLiteral("Не удалось изменить настройку автозапуска."));
            }
        });
#endif
        auto *done = ui::button(QStringLiteral("Готово"), QStringLiteral("Закрыть настройки профиля"),
                                m_profileSettings);
        connect(done, &QPushButton::clicked, m_profileSettings, &QDialog::accept);
        layout->addWidget(done, 0, Qt::AlignRight);
        reloadChatVisibilityPreference();
    }
    if (m_autostartCheck)
        m_autostartCheck->setChecked(autostart::isEnabled());
    m_profileSettings->open();
    m_dismissedChatsCheck->setFocus();
}

void MainWindow::reloadChatVisibilityPreference()
{
    const bool show = m_backend->showDismissedChats();
    if (m_dismissedChatsCheck) {
        const bool canChange = !m_backend->settingsScope().isEmpty() || m_backend->isDemo();
        const QSignalBlocker blocker(m_dismissedChatsCheck);
        m_dismissedChatsCheck->setChecked(show);
        m_dismissedChatsCheck->setEnabled(canChange);
        m_chatSettingsAccountHint->setVisible(!canChange);
    }
    if (m_chatPanel)
        m_chatPanel->setShowDismissedChats(show);
}

bool MainWindow::confirmWorkspaceClose()
{
    if (m_closingWorkspace)
        return false;
    const QScopedValueRollback closing(m_closingWorkspace, true);
    return !m_tasks || m_tasks->confirmDiscard();
}

bool MainWindow::closeWorkspace()
{
    return !m_closingWorkspace && close();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_closingWorkspace) {
        event->ignore();
        return;
    }
    const QScopedValueRollback closing(m_closingWorkspace, true);
    if (m_tasks && !m_tasks->clearTask()) {
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    for (auto *section : std::as_const(m_sectionViews))
        section->windowStateChanged();
}

void MainWindow::hideEvent(QHideEvent *event)
{
    QMainWindow::hideEvent(event);
    for (auto *section : std::as_const(m_sectionViews))
        section->windowStateChanged();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        for (auto *section : std::as_const(m_sectionViews))
            section->windowStateChanged();
    }
    if (event->type() == QEvent::ActivationChange && !isActiveWindow() && m_chatPanel)
        m_chatPanel->windowDeactivated();
}

void MainWindow::onSectionChanged(int index)
{
    for (int i = 0; i < m_sectionViews.size(); ++i) {
        if (i == index)
            m_sectionViews.at(i)->activate();
        else
            m_sectionViews.at(i)->deactivate();
    }
    m_currentSection = index;
    m_stack->setCurrentIndex(index);
    m_backend->setVisibleAreas(sectionAreas(index));
    setStatus(QString());
    refreshCurrentSection(false);
    if (auto *section = currentSection())
        section->shown();
}

void MainWindow::refreshCurrentSection(bool reloadProjectDirectory)
{
    if (auto *section = currentSection())
        section->refresh(reloadProjectDirectory ? ui::SectionRefresh::Full : ui::SectionRefresh::Shown);
}

void MainWindow::onRefresh()
{
    retryFailedAvatars();
    if (m_chatPanel)
        m_chatPanel->resetMessageContext();
    setStatus(QString());
    refreshCurrentSection();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_sectionViews.isEmpty())
        return;
    scheduleAvatars();
    if (m_events)
        m_events->scheduleVisibleNoticeRead();
}

void MainWindow::onFailed(const QString &operation, const QString &reason)
{
    const auto [kind, ids, entry] = parseOperation(operation);
    const bool networkFailure = reason.startsWith(QStringLiteral("Ошибка сети или истекло время ожидания"));
    // These reads are ancillary, or belong to history the user has already left.
    // Access failures and other diagnostics still use the normal failure path.
    if (networkFailure && (kind == OperationKind::Push
        || kind == OperationKind::TaskChatTitles
        || kind == OperationKind::ChatHistoryIdentity
        || kind == OperationKind::Pins))
        return;

    ui::SectionFailure failure{operation, kind, ids, reason, networkFailure, reason};
    for (auto *section : std::as_const(m_sectionViews)) {
        if (section->handleFailure(failure))
            return;
    }
    if (m_tasks && m_tasks->handleFailure(operation, kind, ids, reason, networkFailure, failure.statusPresented))
        return;
    switch (kind) {
    case OperationKind::MessageFileDownload:
        m_messageFiles->downloadFailed(reason);
        return;
    case OperationKind::Person:
        if (m_personDialog && ids.value(0) == m_personId) {
            m_personName->setText(reason);
            ui::setLoadingIndicator(m_personName, false);
        }
        return;
    case OperationKind::UploadChat:
        if (operation != m_upload.operation)
            return;
        m_upload = {};
        break;
    default:
        break;
    }
    if (!failure.statusPresented)
        setStatus(failure.footer);
    if (m_chatPanel)
        m_chatPanel->updateComposers();
    updateWriteAvailability();
}

void MainWindow::onConnectionChanged(bool online)
{
    const bool restored = !m_online && online;
    m_online = online;
    m_mode->setText(m_backend->isDemo() ? QStringLiteral("Демо")
                                      : (online ? QStringLiteral("В сети") : QStringLiteral("Нет связи")));
    m_mode->setProperty("online", online);
    m_mode->style()->unpolish(m_mode);
    m_mode->style()->polish(m_mode);
    if (m_chatPanel)
        m_chatPanel->updateComposers();
    updateWriteAvailability();
    for (auto *section : std::as_const(m_sectionViews))
        section->connectionChanged(online, restored);
    if (restored) {
        m_messagePreviews->scheduleExternalLinkPreviews();
        retryFailedAvatars();
    }
}

void MainWindow::setStatus(const QString &text, bool loading, bool notice)
{
    ui::applyStatus(m_status, {text, loading, notice});
}

void MainWindow::updateWriteAvailability()
{
    if (m_events)
        m_events->updateNotificationActions();
    if (m_projectsPanel)
        m_projectsPanel->setWriteAvailability(writable(), m_tasks && m_tasks->creationPending());
    if (m_tasks)
        m_tasks->updateWriteState();
}

QString MainWindow::taskLinkFor(const QString &taskId) const
{
    return ui::taskLink(m_backend->portalOrigin(), m_projectsPanel ? m_projectsPanel->currentProjectId() : QString(), taskId);
}

void MainWindow::openTaskCard(const QString &taskId)
{
    if (!m_tasks)
        return;
    m_tasks->openTaskCardForProject(taskId, m_projectsPanel && currentSectionIs(area::projects)
        ? m_projectsPanel->currentProjectId() : QString());
}

QUrl MainWindow::messageLinkDestination(const QString &href) const
{
    const auto target = workspace::messageLinkTarget(href);
    if (target.isEmpty())
        return {};
    QUrl url(target, QUrl::StrictMode);
    if (url.isRelative()) {
        const auto origin = m_backend->portalOrigin();
        if (!origin.isValid() || origin.scheme() != QStringLiteral("https"))
            return {};
        url = origin.resolved(url);
    }
    return workspace::messageWebLink(url.toString(QUrl::FullyEncoded));
}

void MainWindow::openMessageLink(const QString &href, QWidget *source)
{
    const auto url = messageLinkDestination(href);
    if (url.isEmpty())
        return;
    if (url.scheme() == QStringLiteral("https")) {
        if (const auto target = m_linkResolvers.resolve(m_backend->portalOrigin(), url)) {
            if (openNavTarget(*target, {source, url}))
                return;
        }
    }
    if (m_projectsPanel)
        m_projectsPanel->cancelPendingMessageProject();
    QDesktopServices::openUrl(url);
}

void MainWindow::setClientUpdateFeed(ClientUpdateFeed *feed)
{
    if (m_events)
        m_events->setClientUpdateFeed(feed);
}

void MainWindow::openPortalTarget(NotificationTarget target, QWidget *source, const QUrl &messageUrl)
{
    openNavTarget(navTargetOf(target), {source, messageUrl});
}

bool MainWindow::openNavTarget(const NavTarget &target, const ui::Navigator::Context &context)
{
    if (target.entityId.isEmpty())
        return false;
    if (m_projectsPanel)
        m_projectsPanel->cancelPendingMessageProject();
    return m_navigator->open(target, context);
}

void MainWindow::buildNavigation()
{
    registerPortalLinkResolvers(m_linkResolvers);
    for (const auto &descriptor : m_registry.descriptors()) {
        if (descriptor.registerLinks)
            descriptor.registerLinks(m_linkResolvers);
    }
    m_navigator = std::make_unique<ui::Navigator>(
        [this](const QString &id) { return m_sectionViews.value(m_registry.indexOf(id)); },
        [this](const QString &id) {
            if (const auto index = m_registry.indexOf(id); index >= 0 && m_currentSection != index)
                m_sections->setCurrentRow(index);
        });
    // The four built-in targets live in widgets the shell still owns. A handler is registered only
    // when its widget exists: a target without one is not opened, and its link goes to the browser.
    if (m_chatPanel)
    m_navigator->addHandler(QStringLiteral("chats"), QStringLiteral("chat"),
        [this](const NavTarget &nav, const ui::Navigator::Context &) {
            const auto target = notificationTargetOf(nav);
            if (!target)
                return false;
            if (m_tasks && m_tasks->activateChat(*target))
                return true;
            if (m_tasks && !m_tasks->clearTask())
                return false;
            m_chatPanel->openLinkedChat(*target);
            return true;
        });
    if (m_tasks)
    m_navigator->addHandler(QStringLiteral("tasks"), QStringLiteral("task"),
        [this](const NavTarget &nav, const ui::Navigator::Context &) {
            m_tasks->openTaskCardForProject(nav.entityId, nav.params.value(QStringLiteral("projectId")).toString());
            return true;
        });
    m_navigator->addHandler(QStringLiteral("people"), QStringLiteral("person"),
        [this](const NavTarget &nav, const ui::Navigator::Context &context) {
            openPerson(nav.entityId, context.source);
            return true;
        });
    if (m_projectsPanel)
    m_navigator->addHandler(QStringLiteral("projects"), QStringLiteral("project"),
        [this](const NavTarget &nav, const ui::Navigator::Context &context) {
            const auto target = notificationTargetOf(nav);
            return target && m_projectsPanel->openLinkedProject(*target, context.url);
        });
}

void MainWindow::openPerson(const QString &id, QWidget *source)
{
    auto *parentWindow = source ? source->window() : this;
    if (m_personDialog) {
        if (m_personId == id && m_personDialog->parentWidget() == parentWindow) {
            m_personDialog->raise();
            m_personDialog->activateWindow();
            return;
        }
        m_personDialog->close();
    }
    auto *dialog = new QDialog(parentWindow);
    dialog->setObjectName(QStringLiteral("personProfileDialog"));
    dialog->setWindowTitle(QStringLiteral("Профиль сотрудника"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setMinimumWidth(300);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(18, 16, 18, 14);
    auto *heading = new QHBoxLayout;
    m_personAvatar = new ui::AvatarBadge(dialog);
    m_personAvatar->hide();
    heading->addWidget(m_personAvatar);
    m_personName = label(QStringLiteral("Загружаем профиль…"), "conversationTitle", dialog);
    ui::setLoadingIndicator(m_personName, true);
    m_personName->setAccessibleName(QStringLiteral("Имя сотрудника"));
    m_personName->setWordWrap(true);
    heading->addWidget(m_personName, 1);
    layout->addLayout(heading);
    m_personPosition = label({}, "meta", dialog);
    m_personPosition->setAccessibleName(QStringLiteral("Должность"));
    m_personPosition->setWordWrap(true);
    m_personPosition->hide();
    layout->addWidget(m_personPosition);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Закрыть"));
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);
    m_personDialog = dialog;
    m_personId = id;
    m_personAvatarUrl.clear();
    connect(dialog, &QDialog::finished, this, [this, dialog] {
        if (m_personDialog == dialog) {
            m_personDialog = nullptr;
            m_personId.clear();
            m_personAvatarUrl.clear();
        }
    });
    dialog->show();
    m_backend->requestPerson(id);
}

} // namespace bx
