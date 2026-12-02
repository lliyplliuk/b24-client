#include "ui/task_description_view.h"

#include "ui/message_emoji.h"
#include "ui/message_markup.h"
#include "ui/typography.h"
#include "ui/workspace_row_style.h"

#include <QAbstractTextDocumentLayout>
#include <QTextDocument>

namespace bx::ui {

TaskDescriptionView::TaskDescriptionView(QWidget *parent)
    : QTextBrowser(parent)
{
    setObjectName(QStringLiteral("taskDescriptionView"));
    setAccessibleName(QStringLiteral("Текст описания задачи"));
    setFrameShape(QFrame::NoFrame);
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setFocusPolicy(Qt::ClickFocus);
    // The description stands on the section background, the way the painted description row did.
    auto colors = palette();
    colors.setColor(QPalette::Base, Qt::transparent);
    setPalette(colors);
    // The text of the description is as long as it is: the pane of the card scrolls, the text
    // itself never does.
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // The markup of the description comes from the common renderer: it carries no remote
    // resources, only the formatting and the links of the portal markup.
    document()->setDefaultFont(workspace::rowFont(ui::bodyTextPixels));
    document()->setDocumentMargin(0);
    document()->setUndoRedoEnabled(false);
    QTextOption options;
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    document()->setDefaultTextOption(options);
    // The height of the text follows the width the card gives the view.
    auto policy = sizePolicy();
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    // The copy of the text carries the same content: the height is measured on it, so the live
    // document keeps the width of the viewport and is never re-flowed by a measurement.
    m_copy = new QTextDocument(this);
    m_copy->setUndoRedoEnabled(false);
    m_copy->setDocumentMargin(0);
    m_copy->setDefaultFont(document()->defaultFont());
    m_copy->setDefaultTextOption(options);
    connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (m_onLink)
            m_onLink(url.toString(QUrl::FullyEncoded));
    });
}

void TaskDescriptionView::setDescription(const QString &markup)
{
    showMarkup(markup);
}

QString TaskDescriptionView::descriptionText() const
{
    return document()->toPlainText();
}

void TaskDescriptionView::setOnLink(std::function<void(const QString &)> handler)
{
    m_onLink = std::move(handler);
}

void TaskDescriptionView::setOnLayout(std::function<void()> handler)
{
    m_onLayout = std::move(handler);
}

bool TaskDescriptionView::hasHeightForWidth() const
{
    return true;
}

int TaskDescriptionView::heightForWidth(int width) const
{
    // The height of the text at the given width. The card asks for it while it lays itself out,
    // so the rows below the description keep their place from the very first layout on.
    if (width < 0) {
        // The layout of Qt probes the height without a width: the text keeps the width it has.
        const auto current = document()->textWidth();
        width = current > 0 ? qCeil(current) : qCeil(viewport()->width());
    }
    if (width <= 0)
        return 0;
    if (width == m_measuredWidth)
        return m_measuredHeight;
    const auto height = measureHeight(width);
    m_measuredWidth = width;
    m_measuredHeight = height;
    return height;
}

void TaskDescriptionView::showMarkup(const QString &markup)
{
    fillDocument(document(), markup);
    fillDocument(m_copy, markup);
    // The new text needs a new measurement, and the rows below it move with it.
    invalidateMeasurement();
    updateGeometry();
    if (m_onLayout)
        m_onLayout();
}

void TaskDescriptionView::fillDocument(QTextDocument *document, const QString &markup) const
{
    // The same renderer the chat rows use: the plain text when the markup carries no formatting,
    // the markup html otherwise.
    const auto parsed = workspace::parseMessageMarkup(markup);
    if (markup.trimmed().isEmpty())
        document->setPlainText(QStringLiteral("Описание пока не добавлено"));
    else if (parsed.html.isEmpty())
        document->setPlainText(parsed.plain);
    else
        document->setHtml(parsed.html);
    workspace::applyMessageEmojiFonts(*document);
}

int TaskDescriptionView::measureHeight(int width) const
{
    // The copy of the text answers for the width the layout asks about; the live document keeps
    // the width of the viewport and its own layout.
    m_copy->setDefaultFont(document()->defaultFont());
    m_copy->setDefaultTextOption(document()->defaultTextOption());
    m_copy->setTextWidth(width);
    return qMax(0, qCeil(m_copy->documentLayout()->documentSize().height()));
}

void TaskDescriptionView::invalidateMeasurement()
{
    m_measuredWidth = -1;
    m_measuredHeight = 0;
}

} // namespace bx::ui
