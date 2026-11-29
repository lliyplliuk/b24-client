#pragma once

#include <QFrame>

class QAbstractButton;
class QToolButton;

namespace bx::ui {

// One active filter over the list: its text (a button that edits it) and a close glyph that removes it.
// Delete and Backspace on the focused chip remove it too.
class FilterChip final : public QFrame {
    Q_OBJECT
public:
    FilterChip(const QString &text, QWidget *parent);

    QString text() const;
    QToolButton *label() const { return m_label; }
    QAbstractButton *removeButton() const { return m_remove; }

signals:
    void editRequested();
    void removeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QToolButton *m_label;
    QAbstractButton *m_remove;
};

} // namespace bx::ui
