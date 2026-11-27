#pragma once

#include "app/incoming_call_sound.h"
#include "core/models.h"

#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVector>

class QSystemTrayIcon;

namespace bx {
class Backend;

namespace ui {
class IncomingCallBanner;
}

namespace desktop {

// Shows the newest ringing call in one banner, with a system popup and the stock ring sound.
// Earlier calls come back to the banner when the newer one ends.
class IncomingCallPresenter final : public QObject {
public:
    IncomingCallPresenter(Backend &backend, QSystemTrayIcon &tray, QObject *parent = nullptr);
    ~IncomingCallPresenter() override;

private:
    struct ActiveCall {
        IncomingCall call;
        bool silent = false;
        QUrl browserUrl;
    };

    QUrl browserUrl(const IncomingCall &call) const;
    ActiveCall *find(const QString &id);
    void present(const IncomingCall &call, bool silent);
    void showLatest();
    void finish(const QString &id);
    void answer(const QString &id);
    void updateStatus(const QString &status);

    Backend &m_backend;
    QSystemTrayIcon &m_tray;
    IncomingCallSound m_sound;
    QPointer<ui::IncomingCallBanner> m_banner;
    QVector<ActiveCall> m_calls;
    bool m_dnd = false;
};

} // namespace desktop
} // namespace bx
