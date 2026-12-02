#pragma once

#include <QTextBrowser>
#include <functional>

class QTextDocument;

namespace bx::ui {

// Read-only view of a task description.
//
// The description is shown with the common message markup renderer (the same one the chat rows
// use), but as a text document instead of a painted row: the owner selects the text with the
// mouse, copies it with Ctrl+C and gets the standard context menu («Копировать», «Выделить всё»)
// the way every ordinary text field behaves. Links inside the description stay clickable.
class TaskDescriptionView final : public QTextBrowser {
public:
    explicit TaskDescriptionView(QWidget *parent = nullptr);

    // Shows the description markup; an empty description shows the placeholder.
    void setDescription(const QString &markup);
    // The shown description as plain text, paragraphs separated by newlines.
    QString descriptionText() const;
    // Called with the target of a clicked link.
    void setOnLink(std::function<void(const QString &)> handler);
    // Called when the description text changes the layout of the card.
    void setOnLayout(std::function<void()> handler);

    // The insets the painted description row used: the text stands in the column of the row body.
    static constexpr int textInset = 16;
    static constexpr int textTopInset = 9;
    static constexpr int textBottomInset = 9;

    // The height of the text at the given width, the way the layout of the card asks for it.
    bool hasHeightForWidth() const override;
    int heightForWidth(int width) const override;

private:
    void showMarkup(const QString &markup);
    void fillDocument(QTextDocument *document, const QString &markup) const;
    // The height of the text at the given width, measured on the copy of the text.
    int measureHeight(int width) const;
    void invalidateMeasurement();

    std::function<void(const QString &)> m_onLink;
    std::function<void()> m_onLayout;
    // The copy of the text the height is measured on: the live document keeps the width of the
    // viewport, the copy answers for any width the layout asks about.
    QTextDocument *m_copy = nullptr;
    mutable int m_measuredWidth = -1;
    mutable int m_measuredHeight = 0;
};

} // namespace bx::ui
