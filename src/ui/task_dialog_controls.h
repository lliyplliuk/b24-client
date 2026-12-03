#pragma once

#include <QString>

class QWidget;
class QLabel;
class QPushButton;

namespace bx::ui {

QString editorStyles();
void editor(QWidget *widget);
QPushButton *button(const QString &title, const QString &name, QWidget *parent);

} // namespace bx::ui
