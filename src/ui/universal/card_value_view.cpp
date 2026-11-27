#include "ui/universal/card_value_view.h"

#include "ui/avatar_painter.h"
#include "ui/task_description_editor.h"
#include "ui/theme.h"
#include "ui/universal/field_cell.h"
#include "ui/universal/field_cell_renderer.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QVBoxLayout>
#include <QWidget>

namespace bx::ui {

namespace {

constexpr int kAvatarSize = 22;
constexpr int kMarkSize = 9;
constexpr int kGap = 7;
constexpr int kItemSpacing = 4;

QLabel *plainLabel(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    label->setAccessibleName(text);
    return label;
}

// A title that opens url when the url is known; plain text otherwise.
QLabel *linkLabel(const QString &title, const QUrl &url, QWidget *parent)
{
    if (url.isEmpty() || !url.isValid())
        return plainLabel(title, parent);
    auto *label = new QLabel(parent);
    label->setTextFormat(Qt::RichText);
    label->setText(QStringLiteral("<a href=\"%1\">%2</a>")
                       .arg(url.toString(QUrl::FullyEncoded).toHtmlEscaped(), title.toHtmlEscaped()));
    label->setWordWrap(true);
    label->setOpenExternalLinks(false);
    label->setTextInteractionFlags(Qt::TextBrowserInteraction);
    label->setFocusPolicy(Qt::StrongFocus);
    label->setAccessibleName(title);
    label->setProperty("linkUrl", url);
    return label;
}

QPixmap colorMark(const QColor &color)
{
    QPixmap mark(kMarkSize, kMarkSize);
    mark.fill(Qt::transparent);
    QPainter painter(&mark);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRectF(0, 0, kMarkSize, kMarkSize));
    return mark;
}

// A line of one item: an optional mark (avatar, colour) and the text.
QWidget *itemLine(QWidget *parent, const QPixmap &mark, QLabel *text)
{
    if (mark.isNull())
        return text;
    auto *line = new QWidget(parent);
    auto *layout = new QHBoxLayout(line);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(kGap);
    auto *icon = new QLabel(line);
    icon->setPixmap(mark);
    icon->setFixedSize(mark.size());
    layout->addWidget(icon, 0, Qt::AlignVCenter);
    text->setParent(line);
    layout->addWidget(text, 1);
    line->setAccessibleName(text->accessibleName());
    return line;
}

class Column {
public:
    explicit Column(QWidget *parent) : m_box(new QWidget(parent)), m_layout(new QVBoxLayout(m_box))
    {
        m_layout->setContentsMargins(0, 0, 0, 0);
        m_layout->setSpacing(kItemSpacing);
    }
    void add(QWidget *item, const QString &text)
    {
        m_layout->addWidget(item);
        if (!text.isEmpty())
            m_texts << text;
    }
    QWidget *box() const { return m_box; }
    const QStringList &texts() const { return m_texts; }

private:
    QWidget *m_box;
    QVBoxLayout *m_layout;
    QStringList m_texts;
};

QString itemText(const FieldDescriptor &field, const FieldValue &value, int index, const FieldCellCulture &culture)
{
    return FieldCellRenderer::text(field, value.item(index), culture);
}

void addTexts(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    for (int index = 0; index < value.count(); ++index) {
        const FieldCell cell = FieldCellRenderer::render(field, value.item(index), culture);
        QPixmap mark;
        if (cell.color.isValid())
            mark = colorMark(cell.color);
        column.add(itemLine(column.box(), mark, plainLabel(cell.text, column.box())), cell.text);
    }
}

void addDescriptions(Column &column, const FieldValue &value)
{
    for (int index = 0; index < value.count(); ++index) {
        auto *description = new TaskDescriptionEditor(column.box());
        description->setObjectName(QStringLiteral("cardDescription"));
        description->setBbCode(value.toText(index));
        description->setViewOnly();
        column.add(description, value.toText(index).simplified());
    }
}

void addHtml(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    for (int index = 0; index < value.count(); ++index) {
        auto *label = new QLabel(column.box());
        label->setTextFormat(Qt::RichText);
        label->setText(value.toText(index));
        label->setWordWrap(true);
        label->setOpenExternalLinks(false);
        label->setTextInteractionFlags(Qt::TextBrowserInteraction);
        const QString text = itemText(field, value, index, culture);
        label->setAccessibleName(text);
        column.add(label, text);
    }
}

void addFiles(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    for (int index = 0; index < value.count(); ++index) {
        const QString name = itemText(field, value, index, culture);
        column.add(linkLabel(name, value.toFile(index).url, column.box()), name);
    }
}

void addLinks(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    for (int index = 0; index < value.count(); ++index) {
        const QString title = itemText(field, value, index, culture);
        column.add(linkLabel(title, value.toLink(index).url, column.box()), title);
    }
}

void addMultifields(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    for (int index = 0; index < value.count(); ++index) {
        const FieldMultifieldItem entry = value.toMultifield(index);
        QString text = itemText(field, value, index, culture);
        QString kind = entry.valueType;
        if (const FieldOption *option = field.valueType(entry.valueType); option && !option->title.isEmpty())
            kind = option->title;
        if (!kind.isEmpty())
            text = QStringLiteral("%1 (%2)").arg(text, kind);
        column.add(plainLabel(text, column.box()), text);
    }
}

void addPeople(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture,
               const RequisiteAvatarSource &avatars)
{
    for (int index = 0; index < value.count(); ++index) {
        const FieldCell cell = FieldCellRenderer::render(field, value.item(index), culture);
        const QIcon avatar = requisiteAvatarIcon(avatars, cell.avatarName, cell.avatarUrl, workspace::AvatarKind::Person);
        const QPixmap mark = avatar.pixmap(kAvatarSize, kAvatarSize);
        column.add(itemLine(column.box(), mark, plainLabel(cell.text, column.box())), cell.text);
    }
}

void addComposites(Column &column, const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture)
{
    for (int index = 0; index < value.count(); ++index) {
        const FieldComposite parts = value.toComposite(index);
        for (const QString &code : parts.codes()) {
            const FieldValue part = parts.part(code);
            if (part.isEmpty())
                continue;
            const FieldDescriptor *child = field.child(code);
            const QString caption = child ? child->displayTitle() : code;
            const QString text = child ? FieldCellRenderer::text(*child, part, culture) : part.texts().join(QStringLiteral(", "));
            if (text.isEmpty())
                continue;
            const QString line = QStringLiteral("%1: %2").arg(caption, text);
            column.add(plainLabel(line, column.box()), line);
        }
    }
}

} // namespace

QWidget *createCardValueView(const FieldDescriptor &field, const FieldValue &value, const FieldCellCulture &culture,
                             const RequisiteAvatarSource &avatars, QWidget *parent)
{
    const QString title = field.displayTitle();
    if (value.isEmpty()) {
        QLabel *empty = plainLabel(QStringLiteral("не заполнено"), parent);
        empty->setObjectName(QStringLiteral("cardEmptyValue"));
        empty->setStyleSheet(theme::expand(QStringLiteral("color: @muted@;")));
        empty->setAccessibleName(QStringLiteral("%1: пусто").arg(title));
        return empty;
    }
    Column column(parent);
    switch (field.type) {
    case FieldType::Text: addDescriptions(column, value); break;
    case FieldType::Html: addHtml(column, field, value, culture); break;
    case FieldType::File: addFiles(column, field, value, culture); break;
    case FieldType::EntityLink:
    case FieldType::Client: addLinks(column, field, value, culture); break;
    case FieldType::Multifield: addMultifields(column, field, value, culture); break;
    case FieldType::User: addPeople(column, field, value, culture, avatars); break;
    case FieldType::Composite: addComposites(column, field, value, culture); break;
    default: addTexts(column, field, value, culture); break;
    }
    QWidget *box = column.box();
    box->setObjectName(QStringLiteral("cardValue"));
    box->setProperty("itemCount", value.count());
    box->setAccessibleName(QStringLiteral("%1: %2").arg(title, column.texts().join(QStringLiteral(", "))));
    return box;
}

} // namespace bx::ui
