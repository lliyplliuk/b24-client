#include "ui/task_dialog_controls.h"
#include "ui/theme.h"

#include "ui/workspace_presentation.h"

#include <QPushButton>

namespace bx::ui {

QString editorStyles()
{
    return theme::expand(QStringLiteral(R"(
        QDialog[workspaceDialog="true"] { background: @background@; }
        QLineEdit#workspaceEditor, QPlainTextEdit#workspaceEditor, QComboBox#workspaceEditor, QDateTimeEdit#workspaceEditor {
            color: @ink@; background: @surface@; border: 1px solid @inputBorder@;
            border-radius: @rControl@px; padding: @sXs@px @sS@px;
            selection-background-color: @accent@; selection-color: @surface@;
        }
        QLineEdit#workspaceEditor:focus, QPlainTextEdit#workspaceEditor:focus,
        QComboBox#workspaceEditor:focus, QDateTimeEdit#workspaceEditor:focus { border-color: @accent@; }
        QLineEdit#workspaceEditor:read-only, QPlainTextEdit#workspaceEditor:read-only { background: @directory@; }
        QLabel#fieldCaption, QLabel#taskPickerCaption { color: @inkSoft@; font-size: 14px; font-weight: 600; }
        QWidget#taskSection { background: @surface@; border: 1px solid @border@; border-radius: @rBrand@px; }
        QWidget#taskDetailsPane, QScrollArea#taskDetailsScroll { background: @background@; border: 0; }
        QLabel#taskCardHeading { color: @ink@; font-size: 18px; font-weight: 650; }
        QLabel#taskSectionHeading { color: @accent@; font-size: 18px; font-weight: 650; }
        QPushButton#taskRequisiteRow { background: @button@; border: 1px solid @borderSoft@; border-radius: @rSmall@px; }
        QPushButton#taskRequisiteRow:hover { background: @buttonHover@; border-color: @borderFocus@; }
        QPushButton#taskRequisiteRow:focus { border-color: @accent@; }
        QPushButton#taskRequisiteRow:disabled { background: transparent; border-color: transparent; }
        QLabel#taskRequisiteValue { color: @ink@; }
        QPushButton#taskRequisiteRow[stageField="true"]:enabled QLabel#taskRequisiteValue { color: @accent@; font-weight: 600; }
        QWidget#taskRequisiteDivider { background: @border@; }
        QFrame#taskRequisitePopup { background: @surface@; border: 1px solid @borderFocus@; border-radius: @rBadge@px; }
        QListWidget#taskRequisiteChoices { background: @surface@; border: 0; outline: none; color: @ink@; }
        QWidget#taskPickerCurrent { background: @tabSelected@; border: 1px solid @tabSelectedBorder@; border-radius: @rControl@px; }
        QWidget#taskPickerPending { background: @selected@; border: 1px solid @directoryBorder@; border-radius: @rControl@px; }
        QLabel#taskPickerValue { color: @ink@; font-weight: 600; }
        QLabel#taskCopyFeedback { color: @accent@; font-size: 14px; }
        QFrame#taskSelectionField { background: @surface@; border: 1px solid @borderFocus@; border-radius: @rControl@px; }
        QLineEdit#taskSelectionSearch { background: transparent; border: 0; color: @ink@; }
        QScrollArea#taskInlineSelectionScroll, QWidget#taskInlineSelectionItems { background: transparent; border: 0; }
        QWidget#taskInlineSelectionPill { background: @tabSelected@; border-radius: @rSmall@px; }
        QWidget#taskInlineSelectionPill[pending="true"] { background: @selected@; }
        QLabel#taskInlineSelectionValue { color: @ink@; font-weight: 600; }
        QWidget#taskInlineDraftDot { background: @accent@; border-radius: @rHandle@px; }
        QPushButton#taskInlineSelectionRemove { padding: 0; background: transparent; border: 0;
                                               color: @inkSoft@; font-size: 14px; }
        QPushButton#taskInlineSelectionRemove:hover, QPushButton#taskInlineSelectionRemove:focus {
            background: @iconHover@; border: 1px solid @splitterHover@; }
        QListWidget#taskContent { background: transparent; }
        QSplitter#taskCardSplitter::handle:hover { background: @splitterHover@; }
        QPushButton#viewToggle:checked { border-color: @accent@; background: @selected@; }
    )"));
}

void editor(QWidget *widget)
{
    widget->setObjectName(QStringLiteral("workspaceEditor"));
    auto palette = widget->palette();
    palette.setColor(QPalette::PlaceholderText, workspace::Muted);
    widget->setPalette(palette);
}

QPushButton *button(const QString &title, const QString &name, QWidget *parent)
{
    auto *result = new QPushButton(title, parent);
    result->setAccessibleName(name);
    result->setAutoDefault(false);
    return result;
}

void setStatusLabel(QLabel *label, const QString &text, bool loading)
{
    label->setText(text);
    setLoadingIndicator(label, loading && !text.isEmpty());
    label->setVisible(!text.isEmpty());
}

void clearStatusLabel(QLabel *label, const QString &text)
{
    if (!text.isEmpty() && label->text() == text)
        setStatusLabel(label, {});
}

} // namespace bx::ui
