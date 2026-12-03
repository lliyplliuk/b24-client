#pragma once

#include "core/nav_target.h"
#include "core/operations.h"

#include <QObject>
#include <QString>
#include <QStringList>

class QWidget;

namespace bx {

class Backend;

namespace ui {

class SectionHost;

// How the shell asks a section to reload: on entering the section, or on F5 / «Обновить».
enum class SectionRefresh { Shown, Full };

// A portal failure offered to each section in turn. A section that owns the operation
// presents it and returns true; otherwise it may adjust the footer text the shell shows.
struct SectionFailure {
    QString operation;
    OperationKind kind = OperationKind::Unknown;
    QStringList ids;
    QString reason;
    bool networkFailure = false;
    QString footer;
    bool statusPresented = false;
};

// What the rail shows for a section besides its title: an unread badge, a second
// caption line with an optional live accent, and the accessible detail text.
struct SectionRailState {
    qint64 unreadCount = 0;
    QString subtitle;
    bool live = false;
    QString detail;
};

struct SectionContext {
    Backend *backend = nullptr;
    bool readOnly = false;
    QWidget *parent = nullptr;
    SectionHost *host = nullptr;
};

// One rail entry of the workspace. The shell drives every section through this interface
// and never needs to know which section it talks to.
class Section : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QWidget *widget() const = 0;
    virtual void activate() = 0;                     // the section is becoming the visible one
    virtual void deactivate() = 0;                   // another section is becoming visible
    virtual void shown() {}                          // after the shell has refreshed the entered section
    virtual void refresh(SectionRefresh kind) = 0;
    virtual void resetAccount(bool previousAccount) = 0;
    virtual bool handleFailure(SectionFailure &failure) = 0;
    virtual SectionRailState railState() const { return {}; }
    // Opens an object inside the section for a Navigator target; false when it is not the section's.
    virtual bool open(const NavTarget &target) { Q_UNUSED(target) return false; }

    // Shell events a section may follow.
    virtual void started() {}                        // the workspace finished construction
    virtual void accountScopeChanged() {}            // every account scope notification
    virtual void connectionChanged(bool online, bool restored) { Q_UNUSED(online) Q_UNUSED(restored) }
    virtual void sessionRecoveryChanged(bool recovering, bool wasRecovering)
    {
        Q_UNUSED(recovering) Q_UNUSED(wasRecovering)
    }
    virtual void windowStateChanged() {}             // shown, hidden, minimized or restored
    virtual void avatarsLoaded() {}                  // a photo arrived in the shell's cache (SectionHost::avatarPhoto)

signals:
    void railStateChanged();
    void statusChanged(const QString &text, bool loading = false, bool notice = false);
    void statusResolved(const QString &text);        // clear this footer if it is still shown
    void avatarsRequested();
    void avatarRowsChanged();
    void refreshRequested();
    void showRequested(bool refreshIfShown);
    void taskRequested(const QString &taskId);
    void linkRequested(const QString &href, QWidget *source);
};

} // namespace ui
} // namespace bx
