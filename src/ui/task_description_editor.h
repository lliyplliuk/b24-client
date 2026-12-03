#pragma once

#include <QWidget>
#include <QKeySequence>
#include <QTextFormat>
#include <QTextBlock>
#include <QImage>

#include <functional>

class QHBoxLayout;
class QLabel;
class QToolButton;

namespace bx::ui::task_description { class Input; }

namespace bx::ui {

class TaskDescriptionEditor final : public QWidget {
    // The card finds the editor by findChild(), which asks for the meta object of the class.
    Q_OBJECT

public:
    explicit TaskDescriptionEditor(QWidget *parent = nullptr);
    void setBbCode(const QString &description);
    void setCompactHeight();
    // Shows the description only: no toolbar, no editing (the calendar event card).
    void setViewOnly();
    // Names the text area for screen readers and sets its placeholder; the task card keeps its own
    // («Описание задачи»), other users name the field they edit.
    void setCaption(const QString &accessibleName, const QString &placeholder);
    // The text area: the widget a form focuses.
    QWidget *inputWidget() const;
    QString bbCode() const;
    void insertAttachment(const QString &diskId, const QString &name = {}, const QSize &imageSize = {});
    void setEditEnabled(bool enabled);
    // The status of the upload: a one-time result (notice) hides itself, a state of a process
    // stays until it is replaced.
    void setUploadStatus(const QString &status, bool loading = false, bool notice = false);
    void setUploadEnabled(bool enabled);
    void setAttachHandler(std::function<void(const QStringList &)> handler);
    void setImagePasteHandler(std::function<void(const QImage &)> handler);

private:
    task_description::Input *m_input = nullptr;
    QWidget *m_tools = nullptr;
    QHBoxLayout *m_toolRow = nullptr;
    QToolButton *m_bold = nullptr;
    QToolButton *m_italic = nullptr;
    QToolButton *m_underline = nullptr;
    QToolButton *m_strike = nullptr;
    QToolButton *m_bullets = nullptr;
    QToolButton *m_numbers = nullptr;
    QToolButton *m_attach = nullptr;
    QLabel *m_upload = nullptr;
    QString m_original;
    bool m_allowUpload = true;

    QToolButton *tool(const QString &title, const QString &accessible, bool checkable = false);
    void bindShortcut(QKeySequence::StandardKey key, QToolButton *button);
    void refreshUpload();
    void apply(const QTextCharFormat &format);
    void formatList(QTextListFormat::Style style, bool active);
    void insertLink();
};

} // namespace bx::ui
