#include "ui/universal/filter_chip.h"

#include "ui/glyph_button.h"
#include "ui/theme.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QToolButton>

namespace bx::ui {

FilterChip::FilterChip(const QString &text, QWidget *parent)
    : QFrame(parent), m_label(new QToolButton(this)),
      m_remove(new GlyphButton(Glyph::Close, QStringLiteral("Убрать фильтр: %1").arg(text), this))
{
    setObjectName(QStringLiteral("filterChip"));
    setFrameShape(QFrame::StyledPanel);
    setStyleSheet(theme::expand(QStringLiteral(
        "QFrame#filterChip { background: @tabSelected@; border: 1px solid @tabSelectedBorder@; border-radius: @rBadge@px; }"
        "QFrame#filterChip QToolButton { background: transparent; border: 0; color: @ink@; font-weight: 600; }")));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(theme::space::S, 0, 0, 0);
    layout->setSpacing(0);
    m_label->setText(text);
    m_label->setToolTip(text);
    m_label->setAutoRaise(true);
    m_label->setFocusPolicy(Qt::StrongFocus);
    m_label->setAccessibleName(QStringLiteral("Фильтр: %1. Изменить").arg(text));
    m_label->installEventFilter(this);
    layout->addWidget(m_label);
    m_remove->setFixedSize(theme::space::Xl + theme::space::Xs, theme::space::Xl + theme::space::Xs);
    m_remove->setFocusPolicy(Qt::StrongFocus);
    layout->addWidget(m_remove);
    connect(m_label, &QToolButton::clicked, this, &FilterChip::editRequested);
    connect(m_remove, &QAbstractButton::clicked, this, &FilterChip::removeRequested);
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
