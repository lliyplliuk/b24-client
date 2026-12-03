#include "ui/choice_chips.h"

#include "ui/theme.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSizePolicy>

namespace bx::ui {

ChoiceChips::ChoiceChips(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("choiceChips"));
    setStyleSheet(theme::expand(QStringLiteral(
        "QPushButton#choiceChip { background: @surface@; border: 1px solid @border@; border-radius: @rBadge@px;"
        " color: @inkSoft@; padding: 3px @sM@px; font-weight: 600; }"
        "QPushButton#choiceChip:hover { border-color: @accentFocus@; color: @ink@; }"
        "QPushButton#choiceChip:checked { border-color: @accent@; color: @accent@; background: @surface@; }"
        "QPushButton#choiceChip:focus { border-color: @accent@; }")));
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(theme::space::Xs);
    // One group for the whole life of the row: a new set of chips joins the same group.
    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);
    connect(m_group, &QButtonGroup::idClicked, this, [this](int index) { refresh(index); });
}

void ChoiceChips::setChoices(const QStringList &labels)
{
    auto *row = qobject_cast<QHBoxLayout *>(layout());
    if (!row)
        return;
    while (row->count() > 0) {
        auto *chip = row->takeAt(0)->widget();
        // The chip leaves the group before it dies: the group keeps no dead button.
        m_group->removeButton(qobject_cast<QPushButton *>(chip));
        delete chip;
    }
    m_chips.clear();
    for (int i = 0; i < labels.size(); ++i) {
        auto *chip = new QPushButton(labels.at(i), this);
        chip->setObjectName(QStringLiteral("choiceChip"));
        chip->setCheckable(true);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setAccessibleName(labels.at(i));
        chip->setAutoDefault(false);
        // The label of a chip is never cut: the chip keeps the width of its own text with the
        // paddings of the style. The row of the chips grows instead of squeezing the labels.
        chip->setSizePolicy(QSizePolicy::Fixed, chip->sizePolicy().verticalPolicy());
        m_group->addButton(chip, i);
        row->addWidget(chip);
        m_chips.append(chip);
    }
    m_current = m_chips.isEmpty() ? -1 : 0;
    if (!m_chips.isEmpty())
        m_chips.first()->setChecked(true);
}

QPushButton *ChoiceChips::chip(int index) const
{
    if (index < 0 || index >= m_chips.size())
        return nullptr;
    return m_chips.at(index);
}

QPushButton *ChoiceChips::chipFor(const QString &label) const
{
    for (auto *chip : m_chips) {
        if (chip->text() == label)
            return chip;
    }
    return nullptr;
}

int ChoiceChips::currentIndex() const
{
    return m_current;
}

QString ChoiceChips::currentText() const
{
    auto *button = chip(m_current);
    return button ? button->text() : QString();
}

void ChoiceChips::setCurrentIndex(int index)
{
    auto *button = chip(index);
    if (!button)
        return;
    // The exclusive group unchecks the other chips on a click only: a programmatic choice does it here.
    for (auto *other : m_chips) {
        if (other != button)
            other->setChecked(false);
    }
    button->setChecked(true);
    refresh(index);
}

void ChoiceChips::refresh(int index)
{
    if (index < 0 || index >= m_chips.size())
        return;
    m_current = index;
    emit currentChanged(index);
}

} // namespace bx::ui
