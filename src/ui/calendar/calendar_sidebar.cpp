#include "ui/calendar/calendar_sidebar.h"

#include "ui/glyph_button.h"
#include "ui/entity_picker.h"
#include "ui/theme.h"
#include "ui/widget_role.h"

#include <QCalendarWidget>
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTextCharFormat>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace bx::ui {

namespace {

constexpr int kSidebarWidth = 272;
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
    setCollapsed(m_collapsed);
}

void CalendarSidebar::buildUi()
{
    auto *header = new QHBoxLayout;
    header->setContentsMargins(8, 12, 8, 6);
    m_title = new QLabel(QStringLiteral("Календари"), this);
    m_title->setObjectName(QStringLiteral("sectionTitle"));
    m_toggle = new QPushButton(this);
    m_toggle->setFocusPolicy(Qt::TabFocus);
    m_toggle->setFixedWidth(32);
    connect(m_toggle, &QPushButton::clicked, this, [this] { setCollapsed(!m_collapsed); });
    header->addWidget(m_title, 1);
    header->addWidget(m_toggle);

    m_mini = new QCalendarWidget(this);
    m_mini->setAccessibleName(QStringLiteral("Мини-календарь"));
    m_mini->setGridVisible(false);
    m_mini->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    m_mini->setHorizontalHeaderFormat(QCalendarWidget::ShortDayNames);
    m_mini->setLocale(m_culture.names);
    m_mini->setFirstDayOfWeek(m_culture.firstDayOfWeek);
    const auto &palette = theme::palette();
    m_mini->setStyleSheet(
        QStringLiteral("QCalendarWidget QAbstractItemView:enabled { color: %1; background: %2; "
                       "selection-background-color: %3; selection-color: %4; outline: 0; }"
                       "QCalendarWidget QAbstractItemView:disabled { color: %5; }"
                       "QCalendarWidget QWidget#qt_calendar_navigationbar { background: %2; }"
                       "QCalendarWidget QToolButton { color: %1; background: transparent; border: 0; "
                       "padding: 2px 6px; font-weight: 600; }"
                       "QCalendarWidget QToolButton:hover { background: %6; border-radius: %7px; }"
                       "QCalendarWidget QToolButton::menu-indicator { image: none; width: 0; }"
                       "QCalendarWidget QSpinBox { color: %1; background: %2; border: 0; font-weight: 600; }")
            .arg(theme::css(palette.ink), theme::css(palette.surface), theme::css(palette.accent),
                 theme::css(palette.onAccent), theme::css(palette.muted), theme::css(palette.iconHover))
            .arg(theme::radius::Small));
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
    QTextCharFormat weekdayRow;
    weekdayRow.setForeground(palette.muted);
    weekdayRow.setBackground(palette.surface);
    weekdayRow.setFontWeight(QFont::DemiBold);
    m_mini->setHeaderTextFormat(weekdayRow);
    QTextCharFormat weekday;
    weekday.setForeground(palette.ink);
    m_mini->setWeekdayTextFormat(Qt::Saturday, weekday);
    m_mini->setWeekdayTextFormat(Qt::Sunday, weekday);
    // Today: bold accent digits on a tinted tile; the selected date is the solid accent cell, so the two differ.
    QTextCharFormat today;
    today.setForeground(palette.accent);
    today.setBackground(palette.selected);
    today.setFontWeight(QFont::Bold);
    m_mini->setDateTextFormat(QDate::currentDate(), today);
    connect(m_mini, &QCalendarWidget::clicked, this, &CalendarSidebar::dateChosen);

    auto *listHost = new QWidget(this);
    m_list = new QVBoxLayout(listHost);
    m_list->setContentsMargins(8, 4, 8, 4);
    m_list->setSpacing(2);
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(listHost);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("calendarSidebarStatus"));
    m_status->setAccessibleName(QStringLiteral("Состояние календарей"));
    m_status->setWordWrap(true);
    m_status->setContentsMargins(8, 0, 8, 0);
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
    swatches->setSpacing(4);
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
    body->setContentsMargins(0, 0, 0, 8);
    body->setSpacing(6);
    body->addWidget(m_mini);
    body->addWidget(scroll, 1);
    body->addWidget(m_status);
    body->addWidget(m_editor);
    body->addWidget(m_confirm);
    body->addWidget(m_peopleBlock);
    auto *buttons = new QVBoxLayout;
    buttons->setContentsMargins(8, 0, 8, 0);
    buttons->addWidget(create);
    buttons->addWidget(add);
    body->addLayout(buttons);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(header);
    layout->addWidget(m_body, 1);
}

void CalendarSidebar::setCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    m_body->setVisible(!collapsed);
    m_title->setVisible(!collapsed);
    m_toggle->setText(collapsed ? QStringLiteral("›") : QStringLiteral("‹"));
    const auto name = collapsed ? QStringLiteral("Показать список календарей") : QStringLiteral("Скрыть список календарей");
    m_toggle->setAccessibleName(name);
    m_toggle->setToolTip(name);
    setFixedWidth(collapsed ? 48 : kSidebarWidth);
    auto settings = preferences();
    settings.setValue(QStringLiteral("calendar/sidebarCollapsed"), collapsed);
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

void CalendarSidebar::rebuildList()
{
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
    heading->setContentsMargins(0, 8, 0, 2);
    m_list->addWidget(heading);
    for (const auto &calendar : calendars)
        m_list->addWidget(calendarRow(calendar));
}

QWidget *CalendarSidebar::calendarRow(const bx::CalendarSection &calendar)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    auto *check = new QCheckBox(calendar.name, row);
    check->setIcon(dotIcon(QColor(calendar.color)));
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
        layout->addWidget(more);
    } else if (calendar.ownership == CalendarOwnership::Foreign) {
        auto *remove = new GlyphButton(Glyph::Close, QStringLiteral("Убрать календарь: %1").arg(calendar.name), row);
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
