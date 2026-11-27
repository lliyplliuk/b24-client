#include "ui/incoming_call_banner.h"

#include "ui/chat_image_previews.h"

namespace bx::ui {

IncomingCallBanner::IncomingCallBanner(QWidget *parent)
    : QDialog(parent, Qt::Tool | Qt::WindowStaysOnTopHint), m_avatar(new AvatarBadge(this)),
      m_caller(new QLabel(this)), m_type(new QLabel(this)),
      m_browserError(new QLabel(QStringLiteral("Не удалось открыть браузер. Попробуйте ещё раз."), this)),
      m_answer(new QPushButton(QStringLiteral("Ответить в браузере"), this))
{
    setWindowTitle(QStringLiteral("Входящий звонок"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    m_avatar->setObjectName(QStringLiteral("callAvatar"));
    m_caller->setTextFormat(Qt::PlainText);
    m_caller->setWordWrap(true);
    m_caller->setObjectName(QStringLiteral("callCaller"));
    QFont callerFont = m_caller->font();
    callerFont.setBold(true);
    m_caller->setFont(callerFont);
    m_type->setObjectName(QStringLiteral("callType"));
    m_answer->setObjectName(QStringLiteral("answerCall"));
    m_answer->setDefault(true);
    auto *decline = new QPushButton(QStringLiteral("Отклонить"), this);
    decline->setObjectName(QStringLiteral("declineCall"));

    auto *body = new QVBoxLayout(this);
    auto *identity = new QHBoxLayout;
    identity->addWidget(m_avatar);
    auto *labels = new QVBoxLayout;
    labels->addWidget(m_caller);
    labels->addWidget(m_type);
    identity->addLayout(labels, 1);
    body->addLayout(identity);
    body->addWidget(m_browserError);
    auto *actions = new QHBoxLayout;
    actions->addWidget(m_answer);
    actions->addWidget(decline);
    body->addLayout(actions);

    connect(m_answer, &QPushButton::clicked, this, [this] {
        const auto id = m_id;
        emit answerRequested(id);
    });
    connect(decline, &QPushButton::clicked, this, &IncomingCallBanner::reject);
}

void IncomingCallBanner::present(const IncomingCall &call, bool silent, bool canAnswer)
{
    // A new call restarts the ring so that it gets its own sound.
    if (call.id != m_id && m_ringing) {
        m_ringing = false;
        emit ringingChanged(false);
    }
    m_id = call.id;
    m_avatarUrl = call.avatarUrl;
    const auto title = call.callerName.isEmpty() ? QStringLiteral("Неизвестный абонент") : call.callerName;
    m_avatar->setTitle(title);
    m_avatar->setAccessibleName(QStringLiteral("Аватар: %1").arg(title));
    m_caller->setText(title);
    m_type->setText(call.video ? QStringLiteral("Входящий видеозвонок") : QStringLiteral("Входящий аудиозвонок"));
    m_answer->setEnabled(canAnswer);
    m_answer->setToolTip(canAnswer ? QString() : QStringLiteral("Ссылка на портал недоступна"));
    m_browserError->hide();
    show();
    setSilent(silent);
}

void IncomingCallBanner::requestAvatar(Backend &backend)
{
    disconnect(m_avatarConnection);
    if (m_avatarUrl.isEmpty() || m_id.isEmpty())
        return;
    m_avatarConnection = connect(&backend, &Backend::avatarLoaded, this, [this](const QUrl &url, const QByteArray &bytes) {
        if (m_avatarUrl != url)
            return;
        disconnect(m_avatarConnection);
        const auto image = decodeChatPreviewRaster(bytes, m_avatar->size() * m_avatar->devicePixelRatioF());
        m_avatar->setPhoto(QPixmap::fromImage(image));
    });
    backend.requestAvatar(m_avatarUrl);
}

void IncomingCallBanner::setSilent(bool silent)
{
    const bool ringing = !silent && !m_id.isEmpty();
    if (ringing != m_ringing) {
        m_ringing = ringing;
        emit ringingChanged(ringing);
    }
}

void IncomingCallBanner::finish(const QString &id)
{
    if (m_id.isEmpty() || id != m_id)
        return;
    disconnect(m_avatarConnection);
    m_id.clear();
    m_avatarUrl.clear();
    setSilent(true);
    hide();
}

void IncomingCallBanner::reject()
{
    const auto id = m_id;
    finish(id);
    if (!id.isEmpty())
        emit declined(id);
}

} // namespace bx::ui
