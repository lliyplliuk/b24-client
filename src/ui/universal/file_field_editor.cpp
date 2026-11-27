#include "ui/universal/file_field_editor.h"

#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace bx::ui {

FileFieldEditor::FileFieldEditor(const FieldDescriptor &field, QWidget *parent)
    : FieldEditor(field, parent), m_list(new QListWidget(this)),
      m_add(new QPushButton(QStringLiteral("Добавить файл…"), this)),
      m_remove(new QPushButton(QStringLiteral("Убрать"), this))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    m_list->setObjectName(QStringLiteral("fieldFileList"));
    m_list->setAccessibleName(QStringLiteral("%1: файлы").arg(accessibleTitle()));
    m_list->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    m_list->installEventFilter(this);
    layout->addWidget(m_list);
    auto *buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    m_add->setAccessibleName(QStringLiteral("Добавить файл в поле «%1»").arg(accessibleTitle()));
    m_add->setAutoDefault(false);
    buttons->addWidget(m_add);
    m_remove->setAccessibleName(QStringLiteral("Убрать файл из поля «%1»").arg(accessibleTitle()));
    m_remove->setAutoDefault(false);
    buttons->addWidget(m_remove);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    setFocusProxy(m_add);
    connect(m_add, &QPushButton::clicked, this, &FileFieldEditor::chooseFiles);
    connect(m_remove, &QPushButton::clicked, this, [this] { removeFile(m_list->currentRow()); });
    refreshList();
}

void FileFieldEditor::chooseFiles()
{
    const QStringList paths = QFileDialog::getOpenFileNames(this, QStringLiteral("Файлы для поля «%1»").arg(accessibleTitle()));
    addLocalFiles(paths);
}

void FileFieldEditor::addLocalFiles(const QStringList &paths)
{
    bool added = false;
    for (const QString &path : paths) {
        if (path.isEmpty())
            continue;
        bool known = false;
        for (const FieldFile &file : m_files)
            known = known || file.localPath == path;
        if (known)
            continue;
        const QFileInfo info(path);
        FieldFile file;
        file.name = info.fileName();
        file.size = info.size();
        file.localPath = path;
        if (!field().multiple)
            m_files.clear();
        m_files.append(file);
        added = true;
    }
    if (!added)
        return;
    refreshList();
    markEdited();
}

void FileFieldEditor::removeFile(int row)
{
    if (row < 0 || row >= m_files.size())
        return;
    m_files.removeAt(row);
    refreshList();
    if (m_list->count() > 0)
        m_list->setCurrentRow(qMin(row, m_list->count() - 1));
    markEdited();
}

void FileFieldEditor::refreshList()
{
    m_list->clear();
    for (const FieldFile &file : m_files) {
        const QString name = file.name.isEmpty() ? QStringLiteral("Файл %1").arg(file.id) : file.name;
        m_list->addItem(file.isUpload() ? QStringLiteral("%1 · новый").arg(name) : name);
    }
    m_list->setVisible(!m_files.isEmpty());
    m_remove->setVisible(!m_files.isEmpty());
}

bool FileFieldEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_list && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Delete || key == Qt::Key_Backspace) {
            removeFile(m_list->currentRow());
            return true;
        }
    }
    return FieldEditor::eventFilter(watched, event);
}

void FileFieldEditor::load(const FieldValue &value)
{
    m_files.clear();
    for (int i = 0; i < value.count(); ++i)
        m_files.append(value.toFile(i));
    refreshList();
}

FieldValue FileFieldEditor::current() const
{
    if (field().multiple)
        return FieldValue::files(m_files);
    return m_files.isEmpty() ? FieldValue::empty(FieldType::File) : FieldValue::file(m_files.first());
}

} // namespace bx::ui
