#include "ui/glyph_button.h"
#include "ui/universal/multifield_field_editor.h"

#include "ui/task_dialog_controls.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace bx::ui {

MultifieldFieldEditor::MultifieldFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_rowsLayout(new QVBoxLayout), m_add(new QPushButton(QStringLiteral("Добавить"), this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(4);
    layout->addLayout(m_rowsLayout);
    m_add->setAccessibleName(QStringLiteral("Добавить в поле «%1»").arg(accessibleTitle()));
    m_add->setAutoDefault(false);
    layout->addWidget(m_add, 0, Qt::AlignLeft);
    setFocusProxy(m_add);
    connect(m_add, &QPushButton::clicked, this, &MultifieldFieldEditor::addRow);
}

QString MultifieldFieldEditor::placeholder() const
{
    const QString &kind = field().subtype;
    if (kind == QLatin1String("phone"))
        return QStringLiteral("Телефон");
    if (kind == QLatin1String("email"))
        return QStringLiteral("E-mail");
    if (kind == QLatin1String("web"))
        return QStringLiteral("Адрес сайта");
    if (kind == QLatin1String("im"))
        return QStringLiteral("Мессенджер");
    return QStringLiteral("Значение");
}

MultifieldFieldEditor::Row &MultifieldFieldEditor::appendRow(const FieldMultifieldItem &item)
{
    Row row;
    row.id = item.id;
    row.box = new QWidget(this);
    auto *line = new QHBoxLayout(row.box);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(4);
    const int number = int(m_rows.size()) + 1;
    row.type = new QComboBox(row.box);
    editor(row.type);
    row.type->setAccessibleName(QStringLiteral("%1 %2: тип").arg(accessibleTitle()).arg(number));
    for (const FieldOption &option : field().valueTypes)
        row.type->addItem(option.title.isEmpty() ? option.id : option.title, option.id);
    if (!item.valueType.isEmpty() && row.type->findData(item.valueType) < 0)
        row.type->addItem(item.valueType, item.valueType);
    const int typeIndex = item.valueType.isEmpty() ? 0 : row.type->findData(item.valueType);
    row.type->setCurrentIndex(row.type->count() > 0 ? qMax(0, typeIndex) : -1);
    row.type->setVisible(row.type->count() > 0);
    line->addWidget(row.type);
    row.value = new QLineEdit(item.value, row.box);
    editor(row.value);
    row.value->setAccessibleName(QStringLiteral("%1 %2").arg(accessibleTitle()).arg(number));
    row.value->setPlaceholderText(placeholder());
    line->addWidget(row.value, 1);
    row.remove = new GlyphButton(Glyph::Close, QString(), row.box);
    row.remove->setAccessibleName(QStringLiteral("Убрать %1 %2").arg(accessibleTitle()).arg(number));
    row.remove->setToolTip(row.remove->accessibleName());
    row.remove->setAutoDefault(false);
    line->addWidget(row.remove);
    m_rowsLayout->addWidget(row.box);

    QWidget *box = row.box;
    connect(row.type, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { markEdited(); });
    connect(row.value, &QLineEdit::textEdited, this, [this] { markEdited(); });
    connect(row.remove, &QPushButton::clicked, this, [this, box] {
        for (int i = 0; i < m_rows.size(); ++i)
            if (m_rows.at(i).box == box) {
                removeRow(i);
                return;
            }
    });
    m_rows.append(row);
    return m_rows.last();
}

void MultifieldFieldEditor::addRow()
{
    Row &row = appendRow({});
    row.value->setFocus();
    markEdited();
}

void MultifieldFieldEditor::removeRow(int row)
{
    if (row < 0 || row >= m_rows.size())
        return;
    QWidget *box = m_rows.at(row).box;
    m_rows.removeAt(row);
    m_rowsLayout->removeWidget(box);
    box->hide();
    box->deleteLater();
    if (!m_rows.isEmpty())
        m_rows.at(qMin(row, int(m_rows.size()) - 1)).value->setFocus();
    else
        m_add->setFocus();
    markEdited();
}

void MultifieldFieldEditor::clearRows()
{
    for (const Row &row : m_rows) {
        m_rowsLayout->removeWidget(row.box);
        delete row.box;
    }
    m_rows.clear();
}

void MultifieldFieldEditor::load(const FieldValue &value)
{
    clearRows();
    for (int i = 0; i < value.count(); ++i)
        appendRow(value.toMultifield(i));
}

FieldValue MultifieldFieldEditor::current() const
{
    QVector<FieldMultifieldItem> items;
    for (const Row &row : m_rows) {
        const QString text = row.value->text().trimmed();
        if (text.isEmpty())
            continue;
        items.append({row.id, row.type->currentData().toString(), text});
    }
    if (field().multiple)
        return FieldValue::multifields(items);
    return items.isEmpty() ? FieldValue::empty(FieldType::Multifield) : FieldValue::multifield(items.first());
}

} // namespace bx::ui
