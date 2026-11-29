#include "ui/calendar/calendar_sidebar.h"

#include "ui/calendar/mini_calendar.h"
#include "ui/glyph_button.h"
#include "ui/entity_picker.h"
#include "ui/theme.h"
#include "ui/widget_role.h"

#include <QCheckBox>
#include <QEvent>
#include <QFocusEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QFontMetrics>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QStyleOptionButton>
#include <QTextCharFormat>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace bx::ui {

namespace {

constexpr int kSidebarWidth = 288; // the widest button («Добавить календарь коллеги») fits at the 16 px body size
constexpr int kDotSize = 12;

QSettings preferences()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QStringLiteral("bitrix24-client"),
                     QStringLiteral("bitrix24-client"));
}

QIcon dotIcon(const QColor &color)
{
    QPixmap pixmap(kDotSize, kDotSize);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color.isValid() ? color : theme::palette().accent);
    painter.drawEllipse(QRectF(0, 0, kDotSize, kDotSize));
    return QIcon(pixmap);
}

QIcon glyphIcon(Glyph glyph, const QColor &color)
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    paintGlyph(painter, glyph, QRectF(0, 0, 16, 16), color);
    return QIcon(pixmap);
}

QPushButton *textButton(const QString &text, QWidget *parent, bool primary = false)
{
    auto *button = new QPushButton(text, parent);
    button->setAccessibleName(text);
    button->setAutoDefault(false);
    if (primary)
        button->setObjectName(QStringLiteral("primary"));
    return button;
}

QFrame *block(const QString &name, QWidget *parent)
{
    auto *frame = new QFrame(parent);
    frame->setObjectName(name);
    theme::setRole(frame, theme::Role::Card);
    frame->hide();
    return frame;
}

// The «show» checkbox of a calendar: its own box is the calendar's colour (filled with a check when
// shown, an outline when not), so the colour needs no separate dot beside the name.
class CalendarCheck final : public QCheckBox {
public:
    CalendarCheck(const QString &text, const QColor &color, QWidget *parent)
        : QCheckBox(text, parent), m_color(color.isValid() ? color : theme::palette().accent)
    {
        setAttribute(Qt::WA_Hover);
    }

    QSize sizeHint() const override
    {
        const QFontMetrics metrics(font());
        return {theme::space::L + theme::space::S + metrics.horizontalAdvance(text()),
                std::max<int>(theme::space::L, metrics.height())};
    }
    QSize minimumSizeHint() const override { return {theme::space::L, sizeHint().height()}; }

protected:
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }

    void paintEvent(QPaintEvent *) override
    {
        const auto &colors = theme::palette();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const double side = theme::space::L;
        const QRectF box(0.5, (height() - side) / 2.0 + 0.5, side - 1, side - 1);
        const bool enabled = isEnabled();
        const QColor base = enabled ? m_color : colors.muted;
        // Hover and press darken the box; a disabled one is the muted token.
        const QColor fill = !enabled ? base : isDown() ? base.darker(130) : underMouse() ? base.darker(112) : base;
        if (isChecked()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(box, theme::radius::Handle, theme::radius::Handle);
            // The tick is white on a dark colour and ink on a light one (the lime and the orange).
            const auto tick = theme::isLightColor(fill) ? colors.ink : colors.onAccent;
            paintGlyph(painter, Glyph::Check, box.adjusted(1, 1, -1, -1), tick);
        } else {
            painter.setPen(QPen(fill, 1.5));
            painter.setBrush(!enabled ? colors.disabled : isDown() ? colors.iconHover : underMouse() ? colors.buttonHover
                                                                                                     : colors.surface);
            painter.drawRoundedRect(box, theme::radius::Handle, theme::radius::Handle);
        }
        if (m_keyboardFocus && hasFocus()) {
            painter.setPen(QPen(colors.accent, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(box.adjusted(-2, -2, 2, 2), theme::radius::Handle + 2, theme::radius::Handle + 2);
        }
        const int left = int(side) + theme::space::S;
        painter.setPen(enabled ? colors.ink : colors.muted);
        painter.setFont(font());
        const QRect textRect(left, 0, std::max(0, width() - left), height());
        painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(text(), Qt::ElideRight, textRect.width()));
    }

    void focusInEvent(QFocusEvent *event) override
    {
        // The ring is for the keyboard; a click that focuses the box does not draw it.
        m_keyboardFocus = event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason
            || event->reason() == Qt::ShortcutFocusReason;
        QCheckBox::focusInEvent(event);
    }

private:
    QColor m_color;
    bool m_keyboardFocus = false;
};

QString ownershipTitle(CalendarOwnership ownership)
{
    switch (ownership) {
    case CalendarOwnership::Own: return QStringLiteral("Мои календари");
    case CalendarOwnership::Shared: return QStringLiteral("Общие календари");
    case CalendarOwnership::Room: return QStringLiteral("Переговорные");
    case CalendarOwnership::Foreign: return QStringLiteral("Календари коллег");
    }
    return {};
}

} // namespace

QIcon CalendarSidebar::colorIcon(const QString &color)
{
    return dotIcon(QColor(color));
}

QStringList CalendarSidebar::colorChoices()
{
    const auto &palette = theme::palette();
    QStringList colors;
    for (const auto &color : {palette.calendarBlue, palette.calendarSky, palette.calendarGreen, palette.calendarLime,
                              palette.calendarOrange, palette.calendarRed, palette.calendarPurple,
                              palette.calendarGray}) {
        const auto css = theme::css(color);
        if (!colors.contains(css))
            colors.append(css);
    }
    return colors;
}

int CalendarSidebar::expandedWidth()
{
    return kSidebarWidth;
}

void CalendarSidebar::setToday(const QDate &date)
{
    m_mini->setToday(date);
}

void CalendarSidebar::setCulture(const CalendarCulture &culture)
{
    m_culture = culture;
    m_mini->setLocale(culture.names);
    m_mini->setFirstDayOfWeek(culture.firstDayOfWeek);
}

CalendarSidebar::CalendarSidebar(CalendarApi *api, const CalendarCulture &culture, QWidget *parent)
    : QWidget(parent), m_api(api), m_culture(culture)
{
    setObjectName(QStringLiteral("calendarSidebar"));
    m_collapsed = preferences().value(QStringLiteral("calendar/sidebarCollapsed"), false).toBool();
    buildUi();
    connect(m_api, &CalendarApi::actionFinished, this,
            [this](const QString &id, CalendarAction) { onActionFinished(id); });
    connect(m_api, &CalendarApi::actionFailed, this,
            [this](const QString &id, CalendarAction, const QString &detail) { onActionFailed(id, detail); });
    applyCollapsed();
}

void CalendarSidebar::buildUi()
{
    auto *header = new QHBoxLayout;
    header->setContentsMargins(theme::space::S, theme::space::M, theme::space::S, theme::space::S);
    m_title = new QLabel(QStringLiteral("Календари"), this);
    m_title->setObjectName(QStringLiteral("sectionTitle"));
    m_toggle = new GlyphButton(Glyph::ChevronLeft, QString(), this);
    m_toggle->setFocusPolicy(Qt::TabFocus);
    connect(m_toggle, &QPushButton::clicked, this, [this] {
        // The click answers what the user sees: it opens a folded sidebar (also one folded by the
        // narrow window) and folds an open one.
        setCollapsed(!isCollapsed());
    });
    header->addWidget(m_title, 1);
    header->addWidget(m_toggle);

    m_mini = new MiniCalendar(this);
    m_mini->setAccessibleName(QStringLiteral("Мини-календарь"));
    m_mini->setGridVisible(false);
    m_mini->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_mini->setHorizontalHeaderFormat(QCalendarWidget::ShortDayNames);
    m_mini->setLocale(m_culture.names);
    m_mini->setFirstDayOfWeek(m_culture.firstDayOfWeek);
    // The same side margins as the header and the list; the view is transparent, the days draw themselves.
    m_mini->setContentsMargins(theme::space::S, 0, theme::space::S, 0);
    m_mini->setStyleSheet(theme::expand(QStringLiteral(
        "QCalendarWidget QAbstractItemView:enabled { color: @ink@; background: transparent; outline: 0; "
        "selection-background-color: transparent; selection-color: @ink@; }"
        "QCalendarWidget QAbstractItemView:disabled { color: @muted@; }"
        "QCalendarWidget QWidget#qt_calendar_navigationbar { background: transparent; }"
        "QCalendarWidget QToolButton { color: @ink@; background: transparent; border: 0; "
        "padding: @sXxs@px @sXs@px; font-weight: 600; }"
        "QCalendarWidget QToolButton:hover { background: @iconHover@; border-radius: @rSmall@px; }"
        "QCalendarWidget QToolButton::menu-indicator { image: none; width: 0; }"
        "QCalendarWidget QSpinBox { color: @ink@; background: transparent; border: 0; font-weight: 600; }")));
    const auto &palette = theme::palette();
    if (auto *prev = m_mini->findChild<QToolButton *>(QStringLiteral("qt_calendar_prevmonth"))) {
        prev->setIcon(glyphIcon(Glyph::ChevronLeft, palette.accent));
        prev->setText({});
        prev->setAccessibleName(QStringLiteral("Предыдущий месяц"));
    }
    if (auto *next = m_mini->findChild<QToolButton *>(QStringLiteral("qt_calendar_nextmonth"))) {
        next->setIcon(glyphIcon(Glyph::ChevronRight, palette.accent));
        next->setText({});
        next->setAccessibleName(QStringLiteral("Следующий месяц"));
    }
    // The day names are muted and of the normal weight, Saturday and Sunday as the rest (as in the month grid).
    QTextCharFormat weekdayRow;
    weekdayRow.setForeground(palette.muted);
    weekdayRow.setBackground(Qt::transparent);
    weekdayRow.setFontWeight(QFont::Normal);
    m_mini->setHeaderTextFormat(weekdayRow);
    QTextCharFormat weekday;
    weekday.setForeground(palette.muted);
    weekday.setFontWeight(QFont::Normal);
    for (const auto day : {Qt::Monday, Qt::Tuesday, Qt::Wednesday, Qt::Thursday, Qt::Friday, Qt::Saturday, Qt::Sunday})
        m_mini->setWeekdayTextFormat(day, weekday);
    connect(m_mini, &QCalendarWidget::clicked, this, &CalendarSidebar::dateChosen);

    auto *listHost = new QWidget(this);
    m_list = new QVBoxLayout(listHost);
    m_list->setContentsMargins(theme::space::S, theme::space::Xs, theme::space::S, theme::space::Xs);
    m_list->setSpacing(theme::space::Xxs);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(listHost);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("calendarSidebarStatus"));
    m_status->setAccessibleName(QStringLiteral("Состояние календарей"));
    m_status->setWordWrap(true);
    m_status->setContentsMargins(theme::space::S, 0, theme::space::S, 0);
    theme::setRole(m_status, theme::Role::EmptyState);
    m_status->hide();

    // Editor of an own calendar: name and a colour of the theme palette.
    m_editor = block(QStringLiteral("calendarEditor"), this);
    auto *editorLayout = new QVBoxLayout(m_editor);
    m_name = new QLineEdit(m_editor);
    m_name->setAccessibleName(QStringLiteral("Название календаря"));
    m_name->setPlaceholderText(QStringLiteral("Название календаря"));
    editorLayout->addWidget(m_name);
    auto *swatches = new QHBoxLayout;
    swatches->setSpacing(theme::space::Xs);
    for (const auto &color : colorChoices()) {
        auto *swatch = new QPushButton(m_editor);
        swatch->setCheckable(true);
        swatch->setAutoExclusive(true);
        swatch->setIcon(dotIcon(QColor(color)));
        swatch->setProperty("calendarColor", color);
        swatch->setAccessibleName(QStringLiteral("Цвет %1").arg(color));
        swatch->setToolTip(color);
        swatch->setFixedWidth(28);
        connect(swatch, &QPushButton::clicked, this, [this, color] { m_color = color; });
        swatches->addWidget(swatch);
        m_swatches.append(swatch);
    }
    swatches->addStretch();
    editorLayout->addLayout(swatches);
    auto *editorButtons = new QHBoxLayout;
    m_save = textButton(QStringLiteral("Сохранить"), m_editor, true);
    auto *cancel = textButton(QStringLiteral("Отмена"), m_editor);
    editorButtons->addWidget(m_save);
    editorButtons->addWidget(cancel);
    editorLayout->addLayout(editorButtons);
    connect(m_name, &QLineEdit::textChanged, this,
            [this](const QString &text) { m_save->setEnabled(!text.trimmed().isEmpty()); });
    connect(m_save, &QPushButton::clicked, this, &CalendarSidebar::saveEditor);
    connect(cancel, &QPushButton::clicked, this, &CalendarSidebar::closeBlocks);

    // Confirmation of a delete: built in, not a system dialog.
    m_confirm = block(QStringLiteral("calendarDeleteConfirm"), this);
    auto *confirmLayout = new QVBoxLayout(m_confirm);
    m_confirmText = new QLabel(m_confirm);
    m_confirmText->setWordWrap(true);
    confirmLayout->addWidget(m_confirmText);
    auto *confirmButtons = new QHBoxLayout;
    auto *confirm = textButton(QStringLiteral("Удалить"), m_confirm, true);
    auto *keep = textButton(QStringLiteral("Не удалять"), m_confirm);
    confirmButtons->addWidget(confirm);
    confirmButtons->addWidget(keep);
    confirmLayout->addLayout(confirmButtons);
    connect(confirm, &QPushButton::clicked, this, [this] {
        if (!m_deleting.isEmpty())
            track(m_api->deleteCalendar(m_deleting));
        closeBlocks();
    });
    connect(keep, &QPushButton::clicked, this, &CalendarSidebar::closeBlocks);

    // A colleague's calendar: the shared EntityPicker (the same one tasks, chats and the event form use).
    m_peopleBlock = block(QStringLiteral("calendarPeopleBlock"), this);
    auto *peopleLayout = new QVBoxLayout(m_peopleBlock);
    m_people = new EntityPicker(QStringLiteral("Календарь коллеги"), false, m_peopleBlock);
    peopleLayout->addWidget(m_people);
    m_people->onChange = [this] {
        if (m_people->people().isEmpty())
            return;
        const auto person = m_people->people().first();
        m_people->setPeople({});
        closeBlocks();
        track(m_api->trackUserCalendars(person.id));
    };

    auto *create = textButton(QStringLiteral("Новый календарь"), this);
    auto *add = textButton(QStringLiteral("Добавить календарь коллеги"), this);
    connect(create, &QPushButton::clicked, this, [this] { openEditor({}); });
    connect(add, &QPushButton::clicked, this, [this] {
        closeBlocks();
        m_peopleBlock->show();
        m_people->input()->setFocus();
        m_people->showInitialSuggestions();
    });

    m_body = new QWidget(this);
    auto *body = new QVBoxLayout(m_body);
    body->setContentsMargins(0, 0, 0, theme::space::S);
    body->setSpacing(theme::space::S);
    body->addWidget(m_mini);
    body->addWidget(scroll, 1);
    body->addWidget(m_status);
    body->addWidget(m_editor);
    body->addWidget(m_confirm);
    body->addWidget(m_peopleBlock);
    auto *buttons = new QVBoxLayout;
    buttons->setContentsMargins(theme::space::S, 0, theme::space::S, 0);
    buttons->addWidget(create);
    buttons->addWidget(add);
    body->addLayout(buttons);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(header);
    layout->addWidget(m_body, 1);
    layout->addStretch(0); // folded, the body is gone: the header stays at the top
}

void CalendarSidebar::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    // Opening it in a window that is too narrow for it is the user's choice, which the window size does not undo.
    m_openedOverFit = !collapsed && m_fitCollapsed;
    auto settings = preferences();
    settings.setValue(QStringLiteral("calendar/sidebarCollapsed"), m_collapsed);
    applyCollapsed();
}

void CalendarSidebar::setFitCollapsed(bool tight)
{
    if (m_fitCollapsed == tight)
        return;
    m_fitCollapsed = tight;
    if (!tight)
        m_openedOverFit = false;
    applyCollapsed();
}

void CalendarSidebar::applyCollapsed()
{
    const bool collapsed = isCollapsed();
    m_body->setVisible(!collapsed);
    m_title->setVisible(!collapsed);
    m_toggle->setGlyph(collapsed ? Glyph::ChevronRight : Glyph::ChevronLeft);
    const auto name = collapsed ? QStringLiteral("Показать список календарей") : QStringLiteral("Скрыть список календарей");
    m_toggle->setAccessibleName(name);
    m_toggle->setToolTip(name);
    setFixedWidth(collapsed ? 48 : kSidebarWidth);
}

void CalendarSidebar::setSelectedDate(const QDate &date)
{
    if (date.isValid() && m_mini->selectedDate() != date)
        m_mini->setSelectedDate(date);
}

void CalendarSidebar::setCalendars(const QVector<bx::CalendarSection> &calendars)
{
    m_calendars = calendars;
    rebuildList();
}

int CalendarSidebar::measureRowHeight() const
{
    return GlyphButton(Glyph::More, QString(), nullptr).height();
}

// The font or the scale changed: the rows already built are fitted again to the new button height.
void CalendarSidebar::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::FontChange && event->type() != QEvent::StyleChange)
        return;
    const int height = measureRowHeight();
    if (height == m_rowHeight)
        return;
    m_rowHeight = height;
    for (auto *check : findChildren<CalendarCheck *>())
        if (auto *row = check->parentWidget(); row && row != this)
            row->setFixedHeight(m_rowHeight);
}

void CalendarSidebar::rebuildList()
{
    // A row is as high as the round button at its end, with or without it.
    if (m_rowHeight == 0)
        m_rowHeight = measureRowHeight();
    while (auto *item = m_list->takeAt(0)) {
        if (auto *widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        }
        delete item;
    }
    for (const auto ownership : {CalendarOwnership::Own, CalendarOwnership::Shared, CalendarOwnership::Room,
                                 CalendarOwnership::Foreign}) {
        QVector<bx::CalendarSection> group;
        std::copy_if(m_calendars.begin(), m_calendars.end(), std::back_inserter(group),
                     [ownership](const bx::CalendarSection &c) { return c.ownership == ownership; });
        if (!group.isEmpty())
            addGroup(ownershipTitle(ownership), group);
    }
    m_list->addStretch();
}

void CalendarSidebar::addGroup(const QString &title, const QVector<bx::CalendarSection> &calendars)
{
    auto *heading = new QLabel(title);
    heading->setObjectName(QStringLiteral("calendarGroup"));
    heading->setAccessibleName(title);
    theme::setRole(heading, theme::Role::EmptyState);
    heading->setContentsMargins(0, theme::space::S, 0, theme::space::Xxs);
    m_list->addWidget(heading);
    for (const auto &calendar : calendars)
        m_list->addWidget(calendarRow(calendar));
}

QWidget *CalendarSidebar::calendarRow(const bx::CalendarSection &calendar)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(theme::space::Xxs);
    row->setFixedHeight(m_rowHeight);
    auto *check = new CalendarCheck(calendar.name, QColor(calendar.color), row);
    check->setChecked(calendar.visible);
    check->setAccessibleName(QStringLiteral("Показывать: %1").arg(calendar.name));
    check->setToolTip(calendar.name);
    layout->addWidget(check, 1);
    const auto id = calendar.id;
    connect(check, &QCheckBox::clicked, this, [this, id](bool checked) {
        for (auto &candidate : m_calendars)
            if (candidate.id == id)
                candidate.visible = checked;
        emit calendarVisibilityChanged(id, checked);
        track(m_api->setCalendarVisible(id, checked));
    });
    if (calendar.ownership == CalendarOwnership::Own) {
        auto *more = new GlyphButton(Glyph::More, QStringLiteral("Действия с календарём: %1").arg(calendar.name), row);
        auto *menu = new QMenu(more);
        menu->setObjectName(QStringLiteral("calendarMenu"));
        menu->addAction(QStringLiteral("Изменить"), this, [this, id] { openEditor(id); });
        menu->addAction(QStringLiteral("Удалить"), this, [this, calendar] { askDelete(calendar); });
        more->setMenu(menu);
        more->setQuiet(true);
        layout->addWidget(more);
    } else if (calendar.ownership == CalendarOwnership::Foreign) {
        auto *remove = new GlyphButton(Glyph::Close, QStringLiteral("Убрать календарь: %1").arg(calendar.name), row);
        remove->setQuiet(true);
        connect(remove, &QPushButton::clicked, this, [this, id] { track(m_api->untrackCalendar(id)); });
        layout->addWidget(remove);
    }
    return row;
}

void CalendarSidebar::track(const QString &request)
{
    setStatus({});
    m_requests.insert(request);
}

void CalendarSidebar::openEditor(const QString &calendarId)
{
    closeBlocks();
    m_editing = calendarId;
    QString name;
    m_color = colorChoices().first();
    for (const auto &calendar : std::as_const(m_calendars)) {
        if (calendar.id == calendarId) {
            name = calendar.name;
            m_color = QColor(calendar.color).isValid() ? theme::css(QColor(calendar.color)) : m_color;
        }
    }
    m_name->setText(name);
    m_save->setEnabled(!name.trimmed().isEmpty());
    for (auto *swatch : std::as_const(m_swatches))
        swatch->setChecked(swatch->property("calendarColor").toString() == m_color);
    m_editor->show();
    m_name->setFocus();
}

void CalendarSidebar::saveEditor()
{
    const auto name = m_name->text().trimmed();
    if (name.isEmpty())
        return;
    track(m_editing.isEmpty() ? m_api->createCalendar(name, m_color)
                              : m_api->updateCalendar(m_editing, name, m_color));
    closeBlocks();
}

void CalendarSidebar::askDelete(const bx::CalendarSection &calendar)
{
    closeBlocks();
    m_deleting = calendar.id;
    m_confirmText->setText(QStringLiteral("Удалить календарь «%1» вместе с его событиями?").arg(calendar.name));
    m_confirm->show();
}

void CalendarSidebar::closeBlocks()
{
    m_editing.clear();
    m_deleting.clear();
    m_editor->hide();
    m_confirm->hide();
    m_peopleBlock->hide();
}

void CalendarSidebar::onActionFinished(const QString &requestId)
{
    m_requests.remove(requestId);
}

void CalendarSidebar::onActionFailed(const QString &requestId, const QString &detail)
{
    if (!m_requests.remove(requestId))
        return;
    setStatus(detail.isEmpty() ? QStringLiteral("Не удалось выполнить действие с календарём") : detail);
}

void CalendarSidebar::setStatus(const QString &text)
{
    m_status->setText(text);
    m_status->setVisible(!text.isEmpty());
}

QString CalendarSidebar::statusText() const
{
    return m_status->isHidden() ? QString() : m_status->text();
}

void CalendarSidebar::setPeopleSearch(PeopleSearch search)
{
    m_search = std::move(search);
    m_people->setSearchHandler([this](const QString &id, const QString &query) {
        if (m_search)
            m_search(id, query);
    });
}

void CalendarSidebar::setPeopleResults(const QString &requestId, const QVector<Person> &people)
{
    m_people->setResults(requestId, people);
}

bool CalendarSidebar::showPeopleError(const QString &requestId)
{
    return m_people->showRequestError(requestId);
}

} // namespace bx::ui
