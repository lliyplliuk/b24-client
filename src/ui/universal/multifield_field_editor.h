#pragma once

#include "core/universal/field_multifield_item.h"
#include "ui/universal/field_editor.h"

#include <QVector>

class QComboBox;
class QLineEdit;
class QPushButton;
class QVBoxLayout;

namespace bx::ui {

// Multifield (phones, e-mails, sites, messengers): a row per item with its value type from
// FieldDescriptor::valueTypes and the value; «Добавить» adds a row, «×» removes one. A row keeps its
// portal id, so a changed phone updates that row instead of adding a new one; a row left blank is
// dropped.
class MultifieldFieldEditor final : public FieldEditor {
public:
    MultifieldFieldEditor(const FieldDescriptor &field, QWidget *parent);

    int rowCount() const { return int(m_rows.size()); }
    QComboBox *typeBox(int row) const { return m_rows.at(row).type; }
    QLineEdit *valueEdit(int row) const { return m_rows.at(row).value; }
    QPushButton *removeButton(int row) const { return m_rows.at(row).remove; }
    QPushButton *addButton() const { return m_add; }
    // Adds an empty row and focuses it.
    void addRow();
    void removeRow(int row);

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;

private:
    struct Row {
        QString id;
        QWidget *box = nullptr;
        QComboBox *type = nullptr;
        QLineEdit *value = nullptr;
        QPushButton *remove = nullptr;
    };
    Row &appendRow(const FieldMultifieldItem &item);
    void clearRows();
    QString placeholder() const;

    QVBoxLayout *m_rowsLayout;
    QPushButton *m_add;
    QVector<Row> m_rows;
};

} // namespace bx::ui
