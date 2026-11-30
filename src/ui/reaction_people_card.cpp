#include "ui/reaction_people_card.h"

#include "core/tunables.h"
#include "ui/avatar_painter.h"
#include "ui/theme.h"
#include "ui/typography.h"
#include "ui/workspace_row_style.h"

#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QScrollBar>
#include <QVBoxLayout>

namespace bx::workspace {
namespace {

const QString cardName = QStringLiteral("reactionPeoplePopup");
constexpr int avatarSide = 22;
constexpr int rowHeight = avatarSide + 2 * theme::space::Xs;
constexpr int cardGap = theme::space::Xs;

class ReactionPeopleCard final : public QFrame {
public:
    explicit ReactionPeopleCard(QWidget *viewport)
        : QFrame(viewport, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
        , m_viewport(viewport)
    {
        setObjectName(cardName);
        setAccessibleName(QStringLiteral("Кто поставил реакцию"));
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        const auto &colors = theme::palette();
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(theme::space::M, theme::space::S, theme::space::S, theme::space::S);
        layout->setSpacing(theme::space::Xs);
        auto *heading = new QHBoxLayout;
        heading->setSpacing(theme::space::Xs);
        m_emoji = new QLabel(this);
        m_emoji->setTextFormat(Qt::PlainText);
        m_emoji->setFont(reactionFont(17));
        heading->addWidget(m_emoji);
        m_heading = new QLabel(this);
        m_heading->setTextFormat(Qt::PlainText);
        m_heading->setFont(rowFont(ui::secondaryTextPixels, true));
        auto headingPalette = m_heading->palette();
        headingPalette.setColor(QPalette::WindowText, colors.inkSoft);
        m_heading->setPalette(headingPalette);
        heading->addWidget(m_heading, 1);
        layout->addLayout(heading);
        m_rows = new QListWidget(this);
        m_rows->setObjectName(QStringLiteral("reactionPeopleList"));
        m_rows->setAccessibleName(QStringLiteral("Поставившие реакцию"));
        m_rows->setSelectionMode(QAbstractItemView::NoSelection);
        m_rows->setFocusPolicy(Qt::NoFocus);
        m_rows->setFrameShape(QFrame::NoFrame);
        m_rows->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        m_rows->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        m_rows->setIconSize(QSize(avatarSide, avatarSide));
        m_rows->setFont(rowFont(ui::secondaryTextPixels));
        m_rows->viewport()->setAutoFillBackground(false);
        auto rowsPalette = m_rows->palette();
        rowsPalette.setColor(QPalette::Base, Qt::transparent);
        rowsPalette.setColor(QPalette::Text, colors.ink);
        m_rows->setPalette(rowsPalette);
        layout->addWidget(m_rows);
        m_footer = new QLabel(this);
        m_footer->setTextFormat(Qt::PlainText);
        m_footer->setFont(rowFont(ui::badgeTextPixels));
        auto footerPalette = m_footer->palette();
        footerPalette.setColor(QPalette::WindowText, colors.muted);
        m_footer->setPalette(footerPalette);
        layout->addWidget(m_footer);
        viewport->installEventFilter(this);
        if (auto *view = viewport->parentWidget())
            view->installEventFilter(this);
        viewport->window()->installEventFilter(this);
        // The chip is gone, moved or of another chat once its rows change.
        if (auto *view = qobject_cast<QAbstractItemView *>(viewport->parentWidget()); view && view->model()) {
            const auto *model = view->model();
            connect(model, &QAbstractItemModel::rowsRemoved, this, &QWidget::hide);
            connect(model, &QAbstractItemModel::modelReset, this, &QWidget::hide);
            connect(model, &QAbstractItemModel::layoutChanged, this, &QWidget::hide);
        }
    }

    void present(const QRect &chip, const ReactionPeople &content)
    {
        m_chip = chip;
        m_emoji->setText(content.emoji);
        m_heading->setText(content.caption);
        m_rows->clear();
        QStringList lines{content.emoji + QLatin1Char(' ') + content.caption};
        for (const auto &person : content.people) {
            auto *row = new QListWidgetItem(personAvatarIcon(person.name, person.photo, avatarSide, devicePixelRatio()),
                                            person.name, m_rows);
            row->setSizeHint(QSize(0, rowHeight));
            lines.append(person.name);
        }
        const auto rest = content.unlisted > 0 ? QStringLiteral("и ещё %1").arg(content.unlisted) : QString();
        if (!rest.isEmpty())
            lines.append(rest);
        if (!content.hint.isEmpty())
            lines.append(content.hint);
        m_footer->setText(rest.isEmpty() ? content.hint
                          : content.hint.isEmpty() ? rest : rest + QLatin1Char('\n') + content.hint);
        m_footer->setHidden(m_footer->text().isEmpty());
        m_rows->setHidden(content.people.isEmpty());
        setAccessibleDescription(lines.join(QLatin1Char('\n')));
        place();
        show();
        raise();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &colors = theme::palette();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath card;
        card.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), theme::radius::Panel, theme::radius::Panel);
        painter.fillPath(card, colors.surface);
        painter.setPen(QPen(colors.border, 1));
        painter.drawPath(card);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::MouseMove:
            if (object == m_viewport
                && !m_chip.contains(static_cast<QMouseEvent *>(event)->position().toPoint()))
                hide();
            break;
        case QEvent::Leave:
            if (object == m_viewport && !geometry().contains(QCursor::pos()))
                hide();
            break;
        case QEvent::WindowDeactivate:
            if (object == m_viewport->window())
                hide();
            break;
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::Hide:
        case QEvent::Resize:
            if (object == m_viewport || object == m_viewport->parentWidget())
                hide();
            break;
        default:
            break;
        }
        return QFrame::eventFilter(object, event);
    }

    void leaveEvent(QEvent *event) override
    {
        const auto pointer = m_viewport->mapFromGlobal(QCursor::pos());
        if (!m_chip.contains(pointer))
            hide();
        QFrame::leaveEvent(event);
    }

private:
    void place()
    {
        const int visible = qMin<int>(m_rows->count(), tunables::kReactionPeopleVisibleRows);
        m_rows->setFixedHeight(visible * rowHeight);
        const int widest = [this] {
            int width = 0;
            const QFontMetrics metrics(m_rows->font());
            for (int row = 0; row < m_rows->count(); ++row)
                width = qMax(width, metrics.horizontalAdvance(m_rows->item(row)->text()));
            return width;
        }();
        const bool scrolls = m_rows->count() > tunables::kReactionPeopleVisibleRows;
        m_rows->setFixedWidth(avatarSide + theme::space::M + widest + theme::space::M
                              + (scrolls ? m_rows->verticalScrollBar()->sizeHint().width() : 0));
        layout()->invalidate();
        layout()->activate();
        setFixedSize(layout()->sizeHint());
        const auto chipTop = m_viewport->mapToGlobal(m_chip.topLeft());
        const auto chipBottom = m_viewport->mapToGlobal(m_chip.bottomLeft());
        const auto *screen = QGuiApplication::screenAt(chipTop);
        const auto available = screen ? screen->availableGeometry() : QRect(chipTop - QPoint(4096, 4096), QSize(8192, 8192));
        const auto size = this->size().boundedTo(available.size());
        setFixedSize(size);
        int y = chipTop.y() - cardGap - size.height();
        if (y < available.top())
            y = chipBottom.y() + cardGap;
        const int x = qBound(available.left(), chipTop.x(), available.right() - size.width() + 1);
        move(x, qBound(available.top(), y, available.bottom() - size.height() + 1));
    }

    QWidget *m_viewport;
    QLabel *m_emoji;
    QLabel *m_heading;
    QListWidget *m_rows;
    QLabel *m_footer;
    QRect m_chip;
};

} // namespace

QWidget *showReactionPeople(QWidget *viewport, const QRect &chip, const ReactionPeople &content)
{
    if (!viewport)
        return nullptr;
    // The card is the only direct child of the viewport with this name (no Q_OBJECT for a cast).
    auto *card = static_cast<ReactionPeopleCard *>(viewport->findChild<QFrame *>(cardName, Qt::FindDirectChildrenOnly));
    if (!card)
        card = new ReactionPeopleCard(viewport);
    card->present(chip, content);
    return card;
}

} // namespace bx::workspace
