#pragma once

#include "ui/task_card_controller.h"
#include "ui/legacy_section_host.h"
#include "ui/notifications_panel.h"
#include "ui/public_link_preview.h"
#include "core/link_resolvers.h"
#include "ui/navigator.h"
#include "ui/section_registry.h"
#include "core/visible_areas.h"

#include <QCache>
#include <QMainWindow>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QVector>

#include <memory>

class QLabel;
class QCheckBox;
class QDialog;
class QListWidget;
class QPushButton;
class QResizeEvent;
class QStackedWidget;
class QTimer;

namespace bx {

class ChatPanel;
class ProjectsPanel;
class WorkspaceMessagePreviews;
namespace ui { class MessageFiles; }
namespace ui { class AvatarBadge; class ChatComposer; }

class MainWindow final : public QMainWindow, private ui::LegacySectionHost {
    Q_OBJECT
public:
    using PublicLinkRequest = std::function<bool(const QUrl &, ui::PublicLinkPreviewFetcher::Completion)>;
    // The workspace shows the sections of the given registry, in its order; the application
    // builds it at its composition root (app/sections.h), tests build their own.
    explicit MainWindow(Backend *backend, const ui::SectionRegistry &sections, bool readOnly = false,
                        QWidget *parent = nullptr, PublicLinkRequest publicLinkRequest = {});
    ~MainWindow() override;

    // Открытие карточки задачи (окно-модальный диалог).
    void openTaskCard(const QString &taskId);
    QString taskLinkFor(const QString &taskId) const;
    // Opens supported portal links in the workspace and other web links in the browser.
    void openMessageLink(const QString &href, QWidget *source = nullptr);
    void setClientUpdateFeed(ClientUpdateFeed *feed);
    void setLogoutAvailable(bool available);
    void setSessionRecoveryAvailable(bool available);
    bool confirmWorkspaceClose();
    bool closeWorkspace();
    // The unread badge a section shows on the rail, e.g. area::chats for the tray and the taskbar.
    qint64 railUnreadCount(const QString &sectionId) const;

signals:
    void railUnreadChanged(const QString &sectionId, qint64 count);
    void logoutRequested();
    void sessionRecoveryRequested();
    void historyClosed(bool task);

public slots:
    // The status line of the window: plain text. A one-time result (notice) hides itself.
    void setStatus(const QString &text, bool loading = false, bool notice = false);
    void onConnectionChanged(bool online);

protected:
    void closeEvent(QCloseEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onSectionChanged(int index);
    void onRefresh();
    void onFailed(const QString &operation, const QString &reason);

private:
    void buildUi();
    void buildSections(QWidget *parent);
    void buildTasks();
    void connectSection(int index, ui::Section *section);
    ui::Section *currentSection() const;
    QWidget *sectionWidget(const QString &id) const;
    bool currentSectionIs(const QString &id) const;
    QSet<QString> sectionAreas(int index) const;
    void applyRailState(int index);
    QString railTooltip(int row) const;
    // ui::LegacySectionHost
    bool portalOnline() const override { return m_online; }
    bool sessionValid() const override;
    const ui::Navigator *navigator() const override { return m_navigator.get(); }
    const QPixmap *avatarPhoto(const QUrl &url) const override { return m_avatars.object(url); }
    void requestAvatarPhoto(const QUrl &url) override { requestAvatar(url); }
    ChatPanel::Workspace chatWorkspace() override;
    ProjectsPanel::Workspace projectsWorkspace() override;
    NotificationsPanel::Workspace notificationsWorkspace() override;
    void refreshTaskCard() override;
    void onAvatarLoaded(const QUrl &url, const QByteArray &bytes);
    void refreshCurrentSection(bool reloadProjectDirectory = true);
    void showProfileSettings();
    void reloadChatVisibilityPreference();
    QUrl messageLinkDestination(const QString &href) const;
    void setRailStatus(int row, const QString &detail);
    void scheduleAvatars();
    // Forget photos that failed to load (kept as empty pictures so they are not asked for again and
    // again) and ask for the visible ones once more: after a refresh, a restored connection or a
    // renewed portal sign-in the same address can load.
    void retryFailedAvatars();
    void loadVisibleAvatars();
    void requestAvatar(const QUrl &url);
    void updateAvatarRows();
    void openPortalTarget(NotificationTarget target, QWidget *source = nullptr, const QUrl &messageUrl = {});
    bool openNavTarget(const NavTarget &target, const ui::Navigator::Context &context);
    void buildNavigation();
    void openPerson(const QString &personId, QWidget *source = nullptr);
    void bindMessageFiles(QListWidget *list, bool linkCards = false);
    void updateWriteAvailability();
    void pickFile(const QString &scope, const QString &kind);
    void sendFromComposer(ui::ComposerSendController &controller, ui::ChatComposer *composer, const QString &id);
    void uploadPastedChatImage(ui::ChatComposer *composer, const QString &scope, bool task, const QString &caption);
    bool writable() const { return !m_readOnly && m_online; }
    ChatPanel *m_chatPanel = nullptr;
    Backend *m_backend;
    bool m_readOnly;
    bool m_online = false;
    bool m_closingWorkspace = false;

    ui::SectionRegistry m_registry;
    LinkResolvers m_linkResolvers;
    std::unique_ptr<ui::Navigator> m_navigator;
    QVector<ui::Section *> m_sectionViews;
    QListWidget *m_sections = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_mode = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_logout = nullptr;
    QWidget *m_sessionRecovery = nullptr;
    QDialog *m_profileSettings = nullptr;
    QCheckBox *m_autostartCheck = nullptr;
    QCheckBox *m_dismissedChatsCheck = nullptr;
    QLabel *m_chatSettingsAccountHint = nullptr;
    WorkspaceUpload m_upload;

    QCache<QUrl, QPixmap> m_avatars{128};
    std::unique_ptr<ui::MessageFiles> m_messageFiles;
    std::unique_ptr<WorkspaceMessagePreviews> m_messagePreviews;
    QSet<QUrl> m_requestedAvatars;
    bool m_avatarUpdateQueued = false;
    std::unique_ptr<TaskCardController> m_tasks;
    ProjectsPanel *m_projectsPanel = nullptr;
    NotificationsPanel *m_events = nullptr;
    QPointer<QDialog> m_personDialog;
    QLabel *m_personName = nullptr;
    QLabel *m_personPosition = nullptr;
    ui::AvatarBadge *m_personAvatar = nullptr;
    QString m_personId;
    QUrl m_personAvatarUrl;

    QString m_accountScope;
    int m_currentSection = 0;
};

} // namespace bx
