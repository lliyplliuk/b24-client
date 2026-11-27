#include "ui/calendar/recurrence_scope_choice.h"

#include "ui/theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace bx::ui {

using namespace Qt::StringLiterals;

namespace {

QPushButton *choiceButton(const QString &name, const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(name);
    button->setAccessibleName(text);
    return button;
}

} // namespace

QVector<RecurrenceScopeChoice::Option> RecurrenceScopeChoice::scopeOptions(bool withThis)
{
    QVector<Option> options;
    if (withThis)
        options.append({RecurrenceScope::This, tr("Только это"), u"This"_s});
    options.append({RecurrenceScope::ThisAndFollowing, tr("Это и следующие"), u"Following"_s});
    options.append({RecurrenceScope::All, tr("Все"), u"All"_s});
    return options;
}

QString RecurrenceScopeChoice::exceptionsWarning()
{
    // The portal overwrites the own times of the exceptions (calendar-live.md, «Повторы — проверено вживую»).
    return tr("«Все»: изменения отдельных дней серии будут сброшены");
}

RecurrenceScopeChoice::RecurrenceScopeChoice(const QString &namePrefix, const QString &title,
                                             const QVector<Option> &options, QWidget *parent)
    : QWidget(parent)
{
    setObjectName(namePrefix);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    if (!title.isEmpty()) {
        auto *caption = new QLabel(title, this);
        caption->setObjectName(namePrefix + u"Title"_s);
        caption->setTextFormat(Qt::PlainText);
        caption->setWordWrap(true);
        layout->addWidget(caption);
    }
    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    for (const auto &option : options) {
        auto *button = choiceButton(namePrefix + option.nameSuffix, option.text, this);
        connect(button, &QPushButton::clicked, this, [this, scope = option.scope] { emit chosen(scope); });
        buttons->addWidget(button);
        m_scopes.append(option.scope);
    }
    auto *cancel = choiceButton(namePrefix + u"Cancel"_s, tr("Отмена"), this);
    connect(cancel, &QPushButton::clicked, this, &RecurrenceScopeChoice::cancelled);
    buttons->addWidget(cancel);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    m_warning = new QLabel(this);
    m_warning->setObjectName(namePrefix + u"Warning"_s);
    m_warning->setTextFormat(Qt::PlainText);
    m_warning->setWordWrap(true);
    m_warning->setStyleSheet(theme::expand(u"color: @danger@;"_s));
    m_warning->hide();
    layout->addWidget(m_warning);
}

RecurrenceScopeChoice *RecurrenceScopeChoice::forDelete(const CalendarEvent &event, const QString &namePrefix,
                                                        QWidget *parent)
{
    if (event.recurrence.isRecurring())
        return new RecurrenceScopeChoice(namePrefix, tr("Событие повторяется. Удалить:"), scopeOptions(), parent);
    return new RecurrenceScopeChoice(namePrefix, tr("Удалить событие?"),
                                     {{RecurrenceScope::This, tr("Удалить"), u"Confirm"_s}}, parent);
}

void RecurrenceScopeChoice::setWarning(const QString &text)
{
    m_warning->setText(text);
    m_warning->setHidden(text.isEmpty());
}

QString RecurrenceScopeChoice::warning() const
{
    return m_warning->isHidden() ? QString() : m_warning->text();
}

QVector<RecurrenceScope> RecurrenceScopeChoice::scopes() const
{
    return m_scopes;
}

} // namespace bx::ui
