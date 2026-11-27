#pragma once

#include "core/backend.h"
#include "ui/avatar_badge.h"

#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace bx::ui {

class IncomingCallBanner final : public QDialog {
    Q_OBJECT
public:
    explicit IncomingCallBanner(QWidget *parent = nullptr);
    void present(const IncomingCall &call, bool silent, bool canAnswer);
    void finish(const QString &id);
    void setSilent(bool silent);
    void browserOpenFailed() { m_browserError->show(); }
    void requestAvatar(Backend &backend);
    QUrl avatarUrl() const { return m_avatarUrl; }
signals:
    void ringingChanged(bool ringing);
    void answerRequested(const QString &id);
    void declined(const QString &id);
protected:
    void reject() override;
private:
    QString m_id;
    QUrl m_avatarUrl;
    AvatarBadge *m_avatar;
    QLabel *m_caller;
    QLabel *m_type;
    QLabel *m_browserError;
    QPushButton *m_answer;
    QMetaObject::Connection m_avatarConnection;
    bool m_ringing = false;
};

} // namespace bx::ui
