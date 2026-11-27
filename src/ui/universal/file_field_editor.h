#pragma once

#include "core/universal/field_file.h"
#include "ui/universal/field_editor.h"

#include <QVector>

class QListWidget;
class QPushButton;

namespace bx::ui {

// File: the files of the field as a list; «Добавить файл…» picks local files to upload (FieldFile
// with localPath), «Убрать» (or Delete) takes the selected one off the field. Files already on the
// portal keep their id. One value: an added file replaces the current one.
class FileFieldEditor final : public FieldEditor {
public:
    FileFieldEditor(const FieldDescriptor &field, QWidget *parent);

    QListWidget *fileList() const { return m_list; }
    QPushButton *addButton() const { return m_add; }
    QPushButton *removeButton() const { return m_remove; }
    // What «Добавить файл…» does after the dialog; files already in the list are skipped.
    void addLocalFiles(const QStringList &paths);
    void removeFile(int row);

protected:
    void load(const FieldValue &value) override;
    FieldValue current() const override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void chooseFiles();
    void refreshList();

    QListWidget *m_list;
    QPushButton *m_add;
    QPushButton *m_remove;
    QVector<FieldFile> m_files;
};

} // namespace bx::ui
