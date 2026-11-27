#include "ui/universal/filter_chip.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QToolButton>

namespace bx::ui {

FilterChip::FilterChip(const QString &text, QWidget *parent)
    : QFrame(parent), m_label(new QToolButton(this)), m_remove(new QToolButton(this))
{
    setObjectName(QStringLiteral("filterChip"));
    setFrameShape(QFrame::StyledPanel);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 0, 0, 0);
    layout->setSpacing(0);
    m_label->setText(text);
    m_label->setToolTip(text);
    m_label->setAutoRaise(true);
    m_label->setFocusPolicy(Qt::StrongFocus);
    m_label->setAccessibleName(QStringLiteral("Фильтр: %1. Изменить").arg(text));
    m_label->installEventFilter(this);
    layout->addWidget(m_label);
    m_remove->setText(QStringLiteral("×"));
    m_remove->setAutoRaise(true);
    m_remove->setFocusPolicy(Qt::StrongFocus);
    m_remove->setAccessibleName(QStringLiteral("Убрать фильтр: %1").arg(text));
    layout->addWidget(m_remove);
    connect(m_label, &QToolButton::clicked, this, &FilterChip::editRequested);
    connect(m_remove, &QToolButton::clicked, this, &FilterChip::removeRequested);
}

QString FilterChip::text() const { return m_label->text(); }

bool FilterChip::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_label && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
            emit removeRequested();
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

} // namespace bx::ui
