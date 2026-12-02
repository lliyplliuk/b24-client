#pragma once

#include <QFrame>
#include <QStringList>
#include <QVector>

class QButtonGroup;
class QPushButton;

namespace bx::ui {

// A row of chips: one choice out of several, one at a time. The chosen chip is outlined with the
// accent color, the others stay plain. The row is the shared choice of every list that filters
// its rows by a kind (the chats of the forwarded message, the tasks of a board).
class ChoiceChips final : public QFrame {
    Q_OBJECT
public:
    explicit ChoiceChips(QWidget *parent = nullptr);

    // The chips of the row: the labels in the order of the choices.
    void setChoices(const QStringList &labels);
    int count() const { return int(m_chips.size()); }
    // The chip of the choice (-1 — none).
    QPushButton *chip(int index) const;
    // The chip with this label (-1 — none).
    QPushButton *chipFor(const QString &label) const;

    int currentIndex() const;
    QString currentText() const;
    void setCurrentIndex(int index);

signals:
    // The choice of the row changed.
    void currentChanged(int index);

private:
    void refresh(int index);

    // One group for the whole life of the row: the chips of the row change, the group stays.
    QButtonGroup *m_group = nullptr;
    QVector<QPushButton *> m_chips;
    int m_current = 0;
};

} // namespace bx::ui
