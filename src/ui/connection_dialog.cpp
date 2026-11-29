#include "ui/connection_dialog.h"
#include "ui/theme.h"

#include "ui/workspace_style.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QStyle>
#include <QVBoxLayout>

namespace bx {
namespace {

const auto connectionStyle = QStringLiteral(R"(
    QDialog#connectionDialog { background: @surface@; }
    QLabel#connectionTitle { color: @ink@; font-size: 28px; font-weight: 700; }
    QLabel#connectionHint { color: @muted@; }
    QLabel#connectionCaption { color: @ink@; font-weight: 650; }
    QLabel#connectionFeedback {
        color: @accent@; background: @selected@; border-radius: @rPanel@; padding: @sS@ @sM@;
    }
    QLabel#connectionFeedback[error="true"] {
        color: @danger@; background: @surface@; border: 1px solid @danger@;
    }
    QLineEdit#connectionAddress {
        color: @ink@; background: @background@; border: 2px solid @inputBorder@;
        border-radius: @rPanel@; min-height: 25px; padding: @sS@ @sM@;
        selection-color: @onAccent@; selection-background-color: @accent@;
    }
    QLineEdit#connectionAddress:hover { border-color: @muted@; }
    QLineEdit#connectionAddress:focus { border-color: @accent@; background: @onAccent@; }
    QPushButton#connectionContinue {
        color: @onAccent@; background: @accent@; border: 2px solid @accent@;
        border-radius: @rPanel@; min-height: 25px; padding: @sS@ @sL@;
        text-align: center; font-weight: 700;
    }
    QPushButton#connectionContinue:hover { background: @accentHover@; border-color: @accentHover@; }
    QPushButton#connectionContinue:pressed { background: @iconPrimaryActive@; border-color: @iconPrimaryActive@; }
    QPushButton#connectionContinue:focus { border-color: @accentFocus@; }
    QPushButton#connectionContinue:disabled { color: @disabledInk@; background: @disabled@; border-color: @disabled@; }
    QPushButton#connectionCancel {
        color: @muted@; background: transparent; border: 2px solid transparent;
        border-radius: @rBrand@; padding: @sS@;
    }
    QPushButton#connectionCancel:hover { background: @buttonHover@; color: @ink@; }
    QPushButton#connectionCancel:focus { border-color: @accent@; }
    QPushButton#connectionCancel:pressed { background: @badge@; }
)");

// Colors of the sign-in illustration: one place, named by what they paint. The picture keeps its own
// dark scheme, so these are not palette tokens.
namespace scene {
const QColor panelTop("#284b57");
const QColor panelBottom("#192e42");
const QColor ringInner("#507782");
const QColor ringOuter("#42636f");
const QColor browserLine("#779ca4");
const QColor browserFill("#264758");
const QColor browserDot("#aac8c6");
const QColor globeLine("#92b5b7");
const QColor cardShadow("#142b3b");
const QColor cardFill("#e4f0ec");
const QColor cardSidebar("#c5ddda");
const QColor cardTitle("#69969a");
const QColor cardRow("#b5d3ce");
const QColor transferFill("#8ccec4");
const QColor transferArrow("#204c57");
} // namespace scene

class ConnectionIllustration final : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QLinearGradient panel(rect().topLeft(), rect().bottomRight());
        panel.setColorAt(0, scene::panelTop);
        panel.setColorAt(1, scene::panelBottom);
        painter.fillRect(rect(), panel);

        const qreal scale = qMin(width() / 270.0, height() / 330.0);
        painter.translate(width() / 2.0, height() / 2.0);
        painter.scale(scale, scale);
        painter.translate(-135, -158);

        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(scene::ringInner, 1));
        painter.drawEllipse(QPointF(135, 160), 105, 105);
        painter.setPen(QPen(scene::ringOuter, 1));
        painter.drawEllipse(QPointF(135, 160), 126, 126);

        paintBrowser(painter);
        paintWorkspace(painter);
        paintTransfer(painter);
    }

private:
    static void paintBrowser(QPainter &painter)
    {
        const QRectF frame(39, 76, 151, 115);
        painter.setPen(QPen(scene::browserLine, 1.3));
        painter.setBrush(scene::browserFill);
        painter.drawRoundedRect(frame, 12, 12);
        painter.drawLine(QPointF(39, 101), QPointF(190, 101));

        painter.setPen(Qt::NoPen);
        painter.setBrush(scene::browserDot);
        for (const auto x : {53, 62, 71})
            painter.drawEllipse(QPointF(x, 89), 1.9, 1.9);
        painter.setPen(QPen(scene::globeLine, 1.3));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(96, 141), 24, 24);
        painter.drawEllipse(QPointF(96, 141), 10, 24);
        painter.drawLine(QPointF(74, 141), QPointF(118, 141));
    }

    static void paintWorkspace(QPainter &painter)
    {
        const QRectF frame(101, 144, 132, 106);
        painter.setPen(Qt::NoPen);
        painter.setBrush(scene::cardShadow);
        painter.drawRoundedRect(frame.translated(0, 5), 12, 12);
        painter.setBrush(scene::cardFill);
        painter.drawRoundedRect(frame, 12, 12);
        painter.setBrush(scene::cardSidebar);
        painter.drawRoundedRect(QRectF(111, 154, 20, 86), 6, 6);
        painter.setBrush(scene::cardTitle);
        painter.drawRoundedRect(QRectF(142, 161, 58, 5), 2.5, 2.5);
        painter.setBrush(scene::cardRow);
        painter.drawRoundedRect(QRectF(142, 175, 69, 13), 5, 5);
        painter.drawRoundedRect(QRectF(155, 195, 57, 13), 5, 5);
        painter.drawRoundedRect(QRectF(142, 215, 46, 12), 5, 5);
    }

    static void paintTransfer(QPainter &painter)
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(scene::transferFill);
        painter.drawEllipse(QPointF(191, 132), 19, 19);
        painter.setPen(QPen(scene::transferArrow, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawLine(QPointF(183, 132), QPointF(198, 132));
        painter.drawPolyline(QPolygonF{QPointF(193, 127), QPointF(198, 132), QPointF(193, 137)});
    }
};

QIcon globeIcon()
{
    QPixmap pixmap(36, 36);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(workspace::Accent, 1.2));
    painter.drawEllipse(QPointF(9, 9), 6.25, 6.25);
    painter.drawEllipse(QPointF(9, 9), 2.8, 6.25);
    painter.drawLine(QPointF(2.75, 9), QPointF(15.25, 9));
    return QIcon(pixmap);
}

} // namespace

ConnectionDialog::ConnectionDialog(const QUrl &prefill, QWidget *parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("connectionDialog"));
    setWindowTitle(tr("Битрикс24"));
    setStyleSheet(theme::expand(connectionStyle));
    setMinimumWidth(438);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    m_illustration = new ConnectionIllustration(this);
    m_illustration->setFixedWidth(254);
    layout->addWidget(m_illustration);

    auto *content = new QVBoxLayout;
    content->setContentsMargins(theme::space::Xl, theme::space::Xl * 2, theme::space::Xl, theme::space::L);
    content->setSpacing(0);
    layout->addLayout(content, 1);
    content->addWidget(workspace::label(tr("Подключение к порталу"), "connectionTitle", this));
    content->addSpacing(theme::space::S);
    content->addWidget(workspace::label(tr("Откроется страница входа Битрикс24 в Chrome. Выберите удобный способ входа."),
                                        "connectionHint", this));
    content->addSpacing(theme::space::Xl);

    auto *caption = workspace::label(tr("&Адрес портала"), "connectionCaption", this);
    content->addWidget(caption);
    content->addSpacing(theme::space::S);

    m_address = new QLineEdit(this);
    m_address->setObjectName(QStringLiteral("connectionAddress"));
    m_address->setAccessibleName(tr("Адрес портала"));
    m_address->setPlaceholderText(QStringLiteral("company.bitrix24.ru"));
    m_address->setMaxLength(2048);
    m_address->setInputMethodHints(Qt::ImhUrlCharactersOnly | Qt::ImhNoPredictiveText);
    auto addressPalette = m_address->palette();
    addressPalette.setColor(QPalette::PlaceholderText, workspace::Muted);
    m_address->setPalette(addressPalette);
    caption->setBuddy(m_address);
    m_address->addAction(globeIcon(), QLineEdit::LeadingPosition);
    if (!prefill.isEmpty()) {
        auto displayAddress = prefill.toDisplayString(QUrl::StripTrailingSlash);
        if (displayAddress.startsWith(QLatin1String("https://")))
            displayAddress.remove(0, 8);
        m_address->setText(displayAddress);
    }
    content->addWidget(m_address);
    content->addSpacing(theme::space::S);

    m_feedback = workspace::label({}, "connectionFeedback", this);
    m_feedback->setAccessibleName(tr("Состояние подключения"));
    m_feedback->hide();
    m_continue = new QPushButton(this);
    m_continue->setObjectName(QStringLiteral("connectionContinue"));
    m_continue->setDefault(true);
    m_continue->setCursor(Qt::PointingHandCursor);
    resetFeedback();
    content->addWidget(m_continue);
    content->addSpacing(theme::space::S);
    content->addWidget(m_feedback);
    content->addStretch();

    auto *cancel = new QPushButton(tr("Отмена"), this);
    cancel->setObjectName(QStringLiteral("connectionCancel"));
    cancel->setAutoDefault(false);
    cancel->setCursor(Qt::PointingHandCursor);
    content->addWidget(cancel, 0, Qt::AlignRight);

    setTabOrder(m_address, m_continue);
    setTabOrder(m_continue, cancel);
    connect(m_continue, &QPushButton::clicked, this, &ConnectionDialog::submit);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_address, &QLineEdit::textEdited, this, [this] {
        resetFeedback();
        emit addressEdited();
    });
    resize(744, 414);
    m_address->setFocus();
}

QUrl ConnectionDialog::normalizePortal(const QString &address)
{
    auto text = address.trimmed();
    if (text.isEmpty() || text.contains(QChar::LineFeed) || text.contains(QChar::CarriageReturn))
        return {};
    if (!text.contains(QStringLiteral("://")))
        text.prepend(QStringLiteral("https://"));
    const QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty()
        || url.authority().contains(QLatin1Char('@')) || url.port() == 0)
        return {};

    auto origin = url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
    if (origin.port() == 443)
        origin.setPort(-1);
    return origin;
}

QUrl ConnectionDialog::portal() const
{
    return normalizePortal(m_address->text());
}

void ConnectionDialog::setCheckingSavedSession()
{
    m_continue->setText(tr("Войти"));
    m_continue->setEnabled(false);
    showFeedback(tr("Проверяем сохранённый вход."), false, true);
}

void ConnectionDialog::setWaiting(const QString &message)
{
    m_continue->setEnabled(true);
    m_continue->setText(tr("Открыть браузер снова"));
    showFeedback(message.isEmpty()
        ? tr("Завершите вход в Битрикс24. Клиент откроется автоматически.")
        : message, false);
}

void ConnectionDialog::setError(const QString &message)
{
    m_continue->setEnabled(true);
    m_continue->setText(tr("Войти"));
    showFeedback(message, true);
}

void ConnectionDialog::resetFeedback()
{
    ui::setLoadingIndicator(m_feedback, false);
    m_feedback->hide();
    m_continue->setEnabled(true);
    m_continue->setText(tr("Войти"));
}

void ConnectionDialog::showFeedback(const QString &message, bool error, bool loading)
{
    m_feedback->setProperty("error", error);
    m_feedback->style()->unpolish(m_feedback);
    m_feedback->style()->polish(m_feedback);
    m_feedback->setText(message);
    ui::setLoadingIndicator(m_feedback, loading);
    m_feedback->setVisible(!message.isEmpty());
}

void ConnectionDialog::submit()
{
    if (!m_continue->isEnabled())
        return;
    const auto origin = portal();
    if (origin.isEmpty()) {
        setError(tr("Введите адрес портала с HTTPS, например company.bitrix24.ru."));
        m_address->setFocus();
        return;
    }
    emit connectRequested(origin);
}

void ConnectionDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    m_illustration->setVisible(event->size().width() >= 674);
}

} // namespace bx
