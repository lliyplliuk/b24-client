#pragma once

#include "core/models.h"
#include <QDialog>

class QLineEdit;

namespace bx {
class Backend;

namespace ui {
class EntityPicker;

class NewChatDialog final : public QDialog {
public:
    NewChatDialog(Backend *backend, QWidget *parent);
    const QVector<TaskPerson> &people() const;
    QString groupTitle() const;
    void showSuggestions();

private:
    EntityPicker *m_people;
    QLineEdit *m_title;
};
} // namespace ui
} // namespace bx
