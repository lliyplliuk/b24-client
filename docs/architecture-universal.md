# Архитектура: все разделы портала на общих модулях

Дата: 2026-11-27. Срез кода: master 3ad624d. Документ — проект, код не менялся.

Основания: решения владельца от 2026-11-27 (все разделы нативно; универсальность не за счёт функций;
веб-вид — только крайний случай; числовые лимиты назначает владелец), инвентарь текущей архитектуры,
исследование API портала, исследование календаря, `docs/feature-gap.md`.

Пометки в тексте:

- **[Ж-N]** — утверждение не проверено на живом портале; номер проверки из раздела 6.0. До проверки задача,
  которая на него опирается, не начинается.
- **[лимит]** — здесь нужно число, которое назначает владелец (сводка в разделе 7.2). В коде до решения
  числа нет: исполнитель пишет в отчёте «нужен лимит».
- Ссылки `файл:строка` — на текущий код.

## 0. Коротко

1. `Backend` замораживается: новые разделы не добавляют в него ни методов, ни сигналов. Раздел приносит свой
   доменный интерфейс (`CalendarApi`, `DiskApi`…) и регистрирует его в реестре доменов.
2. Раздел подключается тремя регистрациями: домен (core), облачный модуль (cloud), секция интерфейса (ui).
   Сброс аккаунта, ошибки, свежесть ответов, pull, счётчики, переходы по ссылкам идут по этим реестрам
   циклом, а не ручными списками. Цель: новый раздел трогает 3 общих файла (список регистраций и два
   CMake), а не 15–20.
3. Универсальные модули У1–У9 строятся на одной модели полей с адаптерами по диалектам портала. Особые
   виды (сетка календаря, планирование спринта, оргструктура, товарные строки, композер письма) пишутся
   отдельно, но на той же инфраструктуре и из тех же деталей (поля, пикеры, файлы, таймлайн).
4. Существующие чаты, задачи и проекты не переписываются. Они сначала оборачиваются в секции, затем по
   одному становятся поставщиками универсальных модулей (канбан задач — первым). Чат переводится
   последним или не переводится вовсе.
5. Первый раздел на новой инфраструктуре — Календарь. Перед ним — 10 задач инфраструктуры и три проверки
   на живом портале.

## 1. Целевая структура

### 1.1. Что такое раздел

Раздел — это до трёх частей в трёх слоях. У каждой свой интерфейс и свой реестр.

| Часть | Слой | Интерфейс | Реестр | Кто реализует |
|---|---|---|---|---|
| Домен: что раздел умеет | core | `DomainApi` и наследник (`CalendarApi`) | `DomainRegistry` | облако, демо, тестовый двойник |
| Облачный модуль: как это делается на портале | cloud | `CloudModule` | список модулей в `CloudBackend` | `CloudCalendar` |
| Секция: как это выглядит | ui | `Section` | `SectionRegistry` | `CalendarSection` |

Раскладка по каталогам (одно правило для всех разделов; один класс — одна пара `.h/.cpp`):

```
src/core/<домен>/     модели, <Домен>Api, демо-реализация
src/cloud/<домен>/    Cloud<Домен> (модуль), декодеры, кодеки запросов
src/ui/<домен>/       <Домен>Section, особые виджеты раздела
src/core/universal/   модель полей, записи, контракты источников (У1–У5, У8)
src/cloud/universal/  диалекты полей, общие источники (CRM-элемент, диск…)
src/ui/universal/     список, карточка, канбан, таймлайн, статья, файлы, рендер разметки
src/app/sections.cpp  единственный список регистраций разделов
```

Сейчас core и cloud собраны в одну библиотеку `bxcore` (CMakeLists.txt:14, 47–77). Граница держится
дисциплиной. Рекомендация: выделить `bxcloud` отдельной статической библиотекой (задача И2), чтобы ui
физически не мог включить облачный заголовок.

### 1.2. Реестр доменов вместо роста Backend

```cpp
// src/core/domain_api.h
class DomainApi : public QObject {
    Q_OBJECT
public:
    explicit DomainApi(QObject *parent);
    virtual QLatin1String domainId() const = 0;          // "calendar", "disk", "crm"
signals:
    void failed(const QString &operation, const QString &detail);
};

// src/core/domain_registry.h
class DomainRegistry {
public:
    void add(DomainApi *api);                             // владеет Backend
    DomainApi *find(QLatin1String domainId) const;        // nullptr — раздел недоступен
    template<typename Api> Api *get() const               // Api::id — статическая константа
    { return qobject_cast<Api *>(find(Api::id)); }
};

// src/core/backend.h — единственное добавление
virtual DomainRegistry &domains() = 0;
```

Правила:

- Доменный интерфейс узкий: только операции своего раздела и свои сигналы. Секция получает `CalendarApi *`
  и не видит остального контракта.
- Один стиль ответа — сигналы с ключом запроса. Колбэки (`LinkPreviewHandler`, `PersonHandler`,
  backend.h:56–65, 182) в новых доменах не заводим.
- `find()` вернул `nullptr` — секция не показывается (демо без данных раздела, портал без модуля, нет прав).
  Так «раздел недоступен» выражается конструктивно, а не пустыми заглушками в базовом классе.
- Общие вещи остаются в `Backend`: сессия, текущий пользователь, люди, `failed`, `accountScopeChanged`,
  `settingsScope()`. Файловый перенос, счётчики и навигация выносятся в общие службы (1.6, 1.7, У5).
- Правило для ревью: дифф, добавляющий член в `Backend` ради нового раздела, отклоняется. Автоматический
  сторож не заводим без инцидента.

### 1.3. Облачный модуль

```cpp
// src/cloud/cloud_module.h
class CloudModule {
public:
    virtual ~CloudModule() = default;
    virtual QLatin1String moduleId() const = 0;
    virtual DomainApi *api() = 0;                               // что отдать в DomainRegistry
    virtual void reset() = 0;                                   // смена аккаунта; чисто виртуальный
    virtual void registerOperations(OperationCatalog &) = 0;    // раздел 3.1
    virtual void registerPull(PullRouter &) {}                  // раздел 3.3
    virtual void registerLinks(LinkResolvers &) {}              // раздел 1.7
    virtual void visibleAreasChanged(const QSet<QString> &) {}  // вместо m_activeSection == N
    virtual bool isCurrentResponse(const ParsedOperation &, const QString &key) const { return true; }
    virtual void operationFailed(const ParsedOperation &, const QString &detail) {}
};

// src/cloud/cloud_module_host.h — всё, что модуль получает от CloudBackend
class CloudModuleHost : public virtual SessionStateHost {
public:
    virtual PortalHttp &http() = 0;
    virtual CloudServiceContext &context() = 0;   // portalOrigin, withCurrentUser, failShape, avatarUrl
    virtual PortalCulture &culture() = 0;         // формат дат портала, часовой пояс (раздел 3.6)
    virtual CounterHub &counters() = 0;
    virtual PullWatches &watches() = 0;
    virtual FileTransfer &files() = 0;            // У5
    virtual PeopleDirectory &people() = 0;        // кэш людей и аватаров, уже есть в cloud_people/cloud_avatars
};
```

`CloudBackend` хранит `std::vector<std::unique_ptr<CloudModule>>` и идёт по нему циклом в четырёх местах,
где сейчас ручные списки:

| Сейчас | Станет |
|---|---|
| `resetAccountScopedState()` перечисляет сервисы (cloud_backend.cpp:206–249) | цикл `module->reset()`; `reset()` чисто виртуальный, забыть нельзя |
| `connect(Backend::failed …)` рассылает ошибки вручную (cloud_backend.cpp:~127–133) | каталог операций знает владельца ключа → `operationFailed` у одного модуля |
| `isCurrentResponse` для всех — в `ProjectsService` (projects_service_board.cpp:616) | диспетчер по владельцу ключа; проектный сервис отвечает только за свои ключи |
| `m_activeSection == 0/1/2` (cloud_backend.h:166, 186; cloud_backend.cpp:454–471) | `visibleAreasChanged({"chats", "calendar:week"})`, строковые идентификаторы |

Модуль не наследует хост-интерфейсы по 11 штук, как сейчас `CloudBackend` (cloud_backend.h:32–34), и не
требует 76 ручных `connect`: его сигналы живут на его же `DomainApi`, секция подключается к ним напрямую.

Общая заготовка свежести ответов, чтобы не повторять «поколения» в каждом модуле:

```cpp
// src/cloud/request_generation.h
class RequestGeneration {
public:
    quint64 begin(const QString &key);                 // новое поколение, старое устаревает
    bool isCurrent(const QString &key, quint64 generation) const;
    void reset();
};
```

### 1.4. Секция интерфейса

```cpp
// src/ui/section.h
class Section : public QObject {
    Q_OBJECT
public:
    virtual QWidget *widget() = 0;
    virtual void activate() = 0;                       // секция стала видимой
    virtual void deactivate() = 0;
    virtual void refresh() = 0;                        // F5 и кнопка «Обновить»
    virtual void resetAccount() = 0;                   // чисто виртуальный
    virtual bool handleFailure(const QString &operation, const QString &detail) = 0;
    virtual bool open(const NavTarget &target) = 0;    // переход по ссылке внутрь секции
    virtual QSet<QString> visibleAreas() const = 0;    // что сообщить облаку
signals:
    void visibleAreasChanged();
    void navigationRequested(const NavTarget &target); // переход в другой раздел
};

// src/ui/section_descriptor.h
struct SectionDescriptor {
    QString id;                    // "chats", "projects", "calendar"
    QString title;
    QString icon;
    QStringList counterKeys;       // ключи CounterHub, сумма идёт в бейдж рейла
    QStringList portalMenuIds;     // пункты меню портала, которые закрывает секция (У7)
    std::function<bool(Backend &)> available;                     // есть ли домен и права
    std::function<Section *(Backend &, QWidget *parent)> create;  // ленивое создание при первом входе
};
```

`MainWindow` перестаёт знать разделы по номерам. Список рейла, стек, `refreshCurrentSection`,
`onSectionChanged`, сброс аккаунта, каскад `handleFailure`, горячие клавиши `Alt+N`
(main_window_ui.cpp:56–57, 91–157, 185–190; main_window.cpp:80–108, 319–355, 381–410, 515–521) строятся
циклом по `SectionRegistry`. Особый бейдж рабочего дня в `SectionRailPainter`
(section_rail_painter.cpp:35–36) становится общим понятием «статус секции» (`Section::railStatus()`),
без знания о рабочем времени в отрисовщике.

Секции создаются лениво: при 20 разделах нельзя строить все панели на старте.

### 1.5. Единственное место регистрации

```cpp
// src/app/sections.cpp
void registerSections(Composition &c)
{
    registerChats(c);          // обёртки над существующим кодом
    registerProjects(c);
    registerNotifications(c);
    registerWorktime(c);
    registerCalendar(c);       // новый раздел = одна строка
}
```

`register<Раздел>` живёт в каталоге раздела и делает три вещи: добавляет облачный модуль (если backend
облачный), демо-домен (если демо), описатель секции. Итог по стоимости раздела:

| Что трогает раздел | Сейчас | Цель |
|---|---|---|
| Общие файлы | ~8 узких мест: backend.h, cloud_backend.h/.cpp, operations.h/.cpp, main_window*, pull_channel.*, обе фикстуры | 3: `sections.cpp`, `CMakeLists.txt`, `tests/CMakeLists.txt` |
| Свои файлы | вперемешку с общими | только в `src/*/<домен>/` и `tests/<домен>/` |

### 1.6. Счётчики

```cpp
// src/core/counter_hub.h
class CounterHub : public QObject {
    Q_OBJECT
public:
    void set(const QString &key, int value);      // "im.chats", "calendar.invites", "crm.deal"
    int value(const QString &key) const;
    void reset();
signals:
    void changed(const QString &key, int value);
};
```

Источники: модуль раздела (свой запрос счётчиков и свои pull-команды), общий источник `main/user_counter`
(счётчики левого меню портала одним событием, `{siteId:{code:value}}`) **[Ж-3]**. Рейл подписан на ключи из
`SectionDescriptor::counterKeys`. Текст бейджа по `row == 0` (main_window.cpp:515–521) уходит.

### 1.7. Переходы по ссылкам

```cpp
// src/core/nav_target.h
struct NavTarget {
    QString sectionId;         // "calendar"
    QString entityType;        // "event", "deal", "file"
    QString entityId;
    QVariantMap params;        // дата экземпляра, категория воронки…
};

// src/core/link_resolver.h
class LinkResolver {
public:
    virtual ~LinkResolver() = default;
    virtual std::optional<NavTarget> resolve(const QUrl &portalUrl) const = 0;
};
```

Каждый модуль регистрирует свой распознаватель URL портала. `Navigator::open(NavTarget)` находит секцию по
`sectionId` и зовёт `Section::open`. Не распознано или секции нет — «открыть в браузере». Существующие
`NotificationTargetKind` (models.h:280), `openPortalTarget` (main_window.cpp:566+), регэкспы в
`core/notification_targets.h:31–61` переводятся в четыре встроенных распознавателя, закрытый enum
дальше не растёт. Это же закрывает п. 13 рейтинга (ссылки портала открываются в приложении).

### 1.8. Привязка к аккаунту

- Облако: `reset()` каждого модуля в цикле; `accountScopeRevision()` доступен через `CloudModuleHost`.
  Ключи запросов новых модулей по умолчанию получают политику `AccountScoped` (раздел 3.1).
- Интерфейс: `Section::resetAccount()` в цикле; настройки секции — только через `settingsScope()`.
- Кэши универсальных модулей (схемы полей, раскладки карточек, меню) хранятся внутри модулей и чистятся
  тем же `reset()`. Отдельных глобальных кэшей не заводим.

### 1.9. Демо и тесты

- `DemoBackend` получает `DomainRegistry` и демо-реализации только тех доменов, для которых есть данные.
  Для разделов на универсальных модулях демо почти бесплатно: `MemoryRecordSource`, `MemoryBoardSource`,
  `MemoryTimelineSource` — источники в памяти, заполняемые из кода или JSON. Они же служат двойниками в
  тестах интерфейса, поэтому `FixtureBackend` (75 override, tests/pilot_fixture.h:123) перестаёт расти.
- `CloudFixture::reply` (if-цепочка, cloud_fixture.cpp:181+) дополняется табличным маршрутом:
  `route("calendar.api.calendarentryajax.loadEntries", responder)` и общим «удержанием» по ключу
  `hold(key)` вместо отдельного поля на сценарий (cloud_fixture.h:163–176). Маршруты раздела лежат в
  `tests/<домен>/<домен>_portal.cpp`.
- Решение владельца 2026-11-27: ответы живого портала в репозиторий не сохраняются, проверки Ж-N делает только
  владелец. Тесты — на заглушках и моках, написанных вручную по структуре, которую прислал владелец.
- TDD без изменений: сначала падающий тест декодера или вида, потом код. Запуск — `nice -n 19 ionice -c3`,
  не больше трёх прогонов одновременно.

### 1.10. Сосуществование и миграция без «большого взрыва»

Порядок такой, что после каждого шага приложение работает и все тесты зелёные.

| Шаг | Что меняется | Что не трогаем |
|---|---|---|
| 1 | Появляются `Section`, `SectionRegistry`; четыре существующие панели обёрнуты адаптерами `ChatSection`, `ProjectsSection`, `NotificationsSection`, `WorktimeSection` | внутренности панелей, `Backend` |
| 2 | `CloudModule`, список модулей; существующие сервисы регистрируются через тонкие адаптеры; номера разделов в облаке заменены областями | `ChatsService`, `TasksService`, `ProjectsService`, `NotificationsService` внутри |
| 3 | `DomainRegistry`; пилот — «Рабочее время» выносится из `CloudBackend` (cloud_worktime.cpp, 758 строк, поля cloud_backend.h:197–212) в `WorktimeApi` + `CloudWorktime`. Из `Backend` уходят 5 методов и 4 сигнала | чаты, задачи, проекты |
| 4 | Каталог операций, маршрутизатор pull: существующие ветки становятся первыми подписчиками | логика обработчиков |
| 5 | Новые разделы пишутся только по новой схеме | — |
| 6 | Канбан задач становится поставщиком У2 (перед Скрамом), карточка задачи — поставщиком полей У1 (перед CRM), файлы сообщений — клиентом У5 (перед Диском) | поведение, тесты `tst_ui_projects`, `tst_cloud_projects` остаются приёмочными |
| 7 | По желанию: уведомления, проекты, задачи переезжают из `Backend` в домены по одному | чат |

Чат (`ChatPanel`, `ChatsService`, `HistoryList`, флаг `bool task` в 63 местах) — самая нагруженная и
протестированная часть. Его контракт в `Backend` остаётся как есть. У3 строится рядом и переиспользует
отрисовщики и композер; замена `bool task` на ключ области — отдельная поздняя задача, не условие для
новых разделов.

## 2. Универсальные модули

Сводка. Подробности — ниже по модулям.

| Модуль | Назначение | Зачатки в коде | Потребители |
|---|---|---|---|
| У1 | Модель полей, диалекты, список, карточка, форма, пикеры, фильтры | `TaskDetailEditor`, `TaskRequisiteRow`, `TaskPeopleInput`, `TaskSelectionField`, `TaskPicker*`, `TaskEdit`, `TaskEditRights`, `workspace_directory` | CRM, смарт-процессы, Склад, Онлайн-запись, Сотрудники, Диск (список), Скрам (бэклог), Почта (список), хвост |
| У2 | Канбан по стадиям | `BoardWidget`, `board_column*`, `board_drag_list`, `board_paging`, `StageManagerDialog`, `stage_color.h` | Задачи (уже), Скрам, CRM, смарт-процессы |
| У3 | Таймлайн и комментарии | `HistoryList`, `HistorySurface`, отрисовщики строк, `ChatComposer`, `reaction_palette`, `TaskHistoryEntry` | Лента, CRM-таймлайн, комментарии к файлу, событию, статье, задаче |
| У4 | Просмотр и редактор статей | `ui/task_description/*`, `TaskDescriptionEditor`, `core/message_markup.*` | Лента, База знаний, описания в CRM и календаре, тело письма |
| У5 | Файлы: перенос, диск, обозреватель | `cloud_message_uploads.cpp`, `cloud_message_downloads.cpp`, `MessageFiles`, `ProjectDiskItem`, `tasks_service_attachments.cpp`, `file_preview_painter` | Диск, Документы, вложения везде |
| У6 | Медиа-звонок | только сигнализация и баннер | Звонки, Видеоконференции |
| У7 | Меню и счётчики с портала | `m_sections`, `SectionRailPainter` | весь клиент |
| У8 | Рендер серверной разметки (Layout JSON, EntityEditor JSON) | нет | CRM-таймлайн, карточки из `*mobile` |
| У9 | Веб-хост (встроенный веб-вид), крайний случай | нет | редактор документов, собственный интерфейс приложений Маркета, BI, конструкторы |
| Общие детали | Сетка времени, кнопки-клавиатуры, пикер сущностей | `people_suggestions`, `gantt_rows` | Календарь, Онлайн-запись, планировщик; уведомления и боты |

### 2.1. У1. Поля, списки, карточки, формы

**Модель (core).** Одна внутренняя модель, пять адаптеров. Свойства поля взяты из мобильной модели
портала `mobile/lib/Field/Type/*` — это готовый перечень типов, на который ложатся все диалекты.

```cpp
// src/core/universal/field_type.h
enum class FieldType {
    String, Text, Integer, Double, Boolean, Date, DateTime, Money, Url, Address, File,
    Enumeration, User, Department, EntityLink, Status, Category, IblockElement, IblockSection,
    Html, Opaque                // Opaque: тип не распознан — показываем как текст, не редактируем
};

// src/core/universal/field_descriptor.h
struct FieldDescriptor {
    QString code;               // "stageId", "UF_CRM_123"
    QString title;
    FieldType type = FieldType::Opaque;
    bool multiple = false;
    bool required = false;
    bool readOnly = false;
    bool immutable = false;     // задаётся только при создании
    bool filterable = false;
    bool sortable = false;
    QVector<FieldOption> options;   // Enumeration, Status
    QString linkEntityType;         // EntityLink: "crm:contact", "disk:file"
    QVariantMap settings;           // особенности типа (валюта, формат адреса)
};

// src/core/universal/entity_schema.h
struct EntitySchema {
    EntityKey entity;               // {domain:"crm", type:"2", scope:"category=5"}
    QVector<FieldDescriptor> fields;
    QString titleField;
    EntityFeatures features;        // стадии, категории, клиент, товары, наблюдатели, корзина…
};

// src/core/universal/record.h
struct Record {
    QString id;
    QHash<QString, FieldValue> values;
    RecordRights rights;            // read, update, remove + запрет по полям
};
struct RecordPatch { QHash<QString, FieldValue> changed; };   // обобщение TaskEdit с optional-полями
```

`FieldValue` — не голый `QVariant`: тип-обёртка со строгими конструкторами по `FieldType`
(`FieldValue::money(amount, currency)`, `::users(ids)`, `::link(type, id)`) и проверкой при записи в
`Record`. Это ответ на риск потери типобезопасности.

**Диалекты (cloud).**

```cpp
// src/cloud/universal/field_dialect.h
class FieldDialect {
public:
    virtual ~FieldDialect() = default;
    virtual EntitySchema decodeSchema(const EntityKey &, const QJsonValue &meta) const = 0;
    virtual std::optional<Record> decodeRecord(const EntitySchema &, const QJsonValue &row) const = 0;
    virtual PortalHttp::Fields encodePatch(const EntitySchema &, const RecordPatch &) const = 0;
    virtual PortalHttp::Fields encodeQuery(const EntitySchema &, const RecordQuery &) const = 0;
};
```

| Диалект | Класс | Источник метаданных | Разделы |
|---|---|---|---|
| 0. Статическая схема | `StaticSchema` | описана в коде раздела | Сотрудники, Диск, Почта (список), задачи |
| A. CRM v2 | `CrmFieldDialect` | `crm.item.fields`, справочники `crm.status.list`, `crm.category.list` | CRM, смарт-процессы |
| B. Пользовательские поля | `UserFieldDialect` | `userfieldconfig.list/get` | дополняет A и C |
| C. Rest Integration View | `RestViewDialect` | `*.getFields` (`{TYPE, ATTRIBUTES[]}`) | Склад, часть Онлайн-записи, Скрам |
| D. REST v3 | `OpenApiDialect` | `*.field.list`, `rest.documentation.openapi` | Структура компании, БЗ 2.0, Почта — если Ж-1 подтвердит сессионный доступ |
| E. EntityEditor JSON | `EntityEditorDialect` | `ENTITY_FIELDS/ENTITY_CONFIG/ENTITY_DATA` из `*mobile`-загрузчиков | карточки CRM, складских документов, бизнес-процессов — если владелец разрешит внутренние контроллеры |

Неизвестный тип поля не роняет запись: поле становится `Opaque`, значение показывается текстом, правка
запрещена, в журнал пишется код типа. Так новые типы портала не ломают раздел.

**Источник записей (core).**

```cpp
// src/core/universal/record_source.h
class RecordSource : public QObject {
    Q_OBJECT
public:
    virtual void requestSchema() = 0;
    virtual void requestPage(const RecordQuery &query, const QString &cursor) = 0;
    virtual void requestRecord(const QString &id) = 0;
    virtual void save(const QString &id, const RecordPatch &patch) = 0;   // пустой id — создание
    virtual void remove(const QString &id) = 0;
    virtual void requestLayout() = 0;                                     // раскладка карточки
signals:
    void schemaLoaded(const EntitySchema &schema);
    void pageLoaded(const RecordQuery &query, const QVector<Record> &rows, const QString &nextCursor);
    void recordLoaded(const Record &record);
    void recordChanged(const QString &id);          // из pull: перечитать или убрать
    void layoutLoaded(const CardLayout &layout);
    void saveRejected(const QString &id, const QVector<FieldError> &errors);  // ошибки по полям
};
```

Размер страницы клиент не назначает: берётся серверный по умолчанию, курсор — что вернул портал.
Если API требует числа явно — **[лимит]**.

**Виды (ui).**

- `RecordListView` — таблица на `QAbstractItemModel`: колонки из схемы, выбор и порядок колонок, сортировка
  по `sortable`, строка поиска, фильтры по `filterable`, подгрузка по курсору, массовые действия.
  Отрисовка ячеек — реестр `FieldCellPainter` по `FieldType` (люди с аватарами — из `TaskRequisiteRow`).
- `RecordCard` — карточка по `CardLayout` (секции × поля, структура `ENTITY_CONFIG` /
  `crm.item.details.configuration.get`); режим просмотра и правки; `RecordPatch` на выходе.
- `FieldEditorFactory` — реестр «тип → редактор». Редакторы людей, списка, привязки вырастают из
  `TaskPeopleInput`, `TaskSelectionField`, `TaskPicker*`; `TaskDetailEditor::Field` (закрытый enum,
  task_detail_editor.h:21–80) заменяется кодами полей.
- `EntityPicker` — общий выбор пользователя, отдела, CRM-сущности, переговорной через
  `ui.entityselector.doSearch` (уже используется в `people_suggestions`).
- Точки расширения карточки: `CardExtension` добавляет вкладку или блок (чек-лист задачи, товары сделки,
  действия со статусом). Так особые части не втискиваются в модель полей, а встают рядом.

**Что нельзя потерять.** Карточка задачи остаётся со всеми особыми частями; на У1 переводятся только её
простые реквизиты, и только когда `RecordCard` покрывает их без регресса (тесты `tst_ui_task_card`).

### 2.2. У2. Канбан по стадиям

```cpp
// src/core/universal/board_source.h
struct BoardCard {
    QString id;
    QString title;
    QString subtitle;
    QVector<PersonRef> people;
    QString amount;                 // уже отформатированная сумма; пусто — не показывать
    QStringList tags;
    QDateTime deadline;
    BoardCardFlags flags;           // просрочено, непрочитанные, закреплено
};
struct BoardColumn {
    QString id; QString title; QColor color;
    int total = -1; QString totalAmount;    // счётчик и сумма в заголовке
    StageSemantics semantics;               // в работе, успех, провал
    bool hasMore = false;
};

class BoardSource : public QObject {
    Q_OBJECT
public:
    virtual void requestColumns() = 0;
    virtual void requestPage(const QString &columnId, const QString &cursor) = 0;
    virtual void move(const QString &cardId, const QString &toColumn, const QString &beforeCardId) = 0;
    virtual void saveColumn(const BoardColumn &column) = 0;
    virtual void removeColumn(const QString &columnId) = 0;
    virtual BoardRights rights() const = 0;
signals:
    void columnsLoaded(const QVector<BoardColumn> &columns);
    void pageLoaded(const QString &columnId, const QVector<BoardCard> &cards, const QString &nextCursor);
    void moveRejected(const QString &cardId, const MoveRejection &why);  // вернуть карточку, показать причину
    void moveNeedsFields(const QString &cardId, const QStringList &fieldCodes); // CRM: обязательные поля стадии
    void cardChanged(const QString &cardId);
};
```

`BoardWidget` (board_widget.h:26–70) уже умеет режимы «канбан/список», перетаскивание с защитой,
постраничную подгрузку колонок. Обобщение: `QVector<Stage>` с `QVector<Task>` (models.h:271–278) заменяется
на `BoardColumn` + `BoardCard`; `BoardCardPainter::addTask(Task)` (board_card_painter.cpp:167–191) рисует
`BoardCard`; сигналы `taskClicked/taskMoveRequested` становятся `cardClicked/cardMoveRequested`.
Первый поставщик — `TaskBoardSource` поверх нынешнего `ProjectsService`: поведение задач не меняется,
это проверяют существующие тесты.

Асинхронный отказ и «заполните обязательные поля» нужны CRM: перенос считается предварительным, пока
источник не подтвердил; на `moveNeedsFields` открывается мини-форма У1.

### 2.3. У3. Таймлайн и комментарии

```cpp
// src/core/universal/timeline_source.h
struct TimelineScope { QString domain; QString entityType; QString entityId; };  // вместо bool task

struct TimelineItem {
    QString id;
    QString stream;                 // "history", "scheduled", "pinned"
    PersonRef author; QDateTime time;
    RichText text;                  // через У4
    QVector<FileRef> files;
    ReactionSummary reactions;
    LayoutNode layout;              // непусто — рисует У8 (CRM), иначе обычная строка комментария
    TimelineItemRights rights;
};

class TimelineSource : public QObject {
    Q_OBJECT
public:
    virtual TimelineScope scope() const = 0;
    virtual TimelineFeatures features() const = 0;   // комментарии, реакции, закрепление, файлы, упоминания
    virtual void requestLatest() = 0;
    virtual void requestOlder(const QString &cursor) = 0;
    virtual void post(const TimelineDraft &draft) = 0;
    virtual void edit(const QString &itemId, const TimelineDraft &draft) = 0;
    virtual void remove(const QString &itemId) = 0;
    virtual void react(const QString &itemId, const QString &reaction, bool on) = 0;
signals:
    void itemsLoaded(const QVector<TimelineItem> &items, const QString &olderCursor);
    void itemChanged(const TimelineItem &item, const QString &movedFromStream);
    void itemRemoved(const QString &itemId);
};
```

`TimelineView` строится рядом с `HistoryList`, а не из него: общий код — отрисовщики строк (файлы, ссылки,
служебные строки), `ChatComposer` с упоминаниями, палитра реакций. Модель `Message` и диалог im в У3
не протекают. Источники: `ForumCommentsSource` (комментарии к событию, файлу, статье), `FeedSource` (посты
и комментарии Ленты), `CrmTimelineSource` (с разметкой У8), `TaskHistorySource` (история задачи).

### 2.4. У4. Просмотр и редактор статей

```cpp
// src/core/universal/rich_text.h
struct RichText { RichFormat format; QString source; };   // BbCode, PortalHtml, Plain

// src/ui/universal/rich_document.h
class RichDocument {
public:
    static QTextDocument *build(const RichText &, const RichResources &, QObject *parent);
    static RichText serialize(const QTextDocument &, RichFormat target);
    static QVector<Heading> outline(const QTextDocument &);     // оглавление
};
```

- `ui/task_description/{bb_code, decoder, safe_document, input, mark}` переносится в `ui/universal/rich/`
  и теряет слово «task» в именах; `TaskDescriptionEditor` становится первым клиентом.
- `SafeDocument` — единственные ворота для чужой разметки: белый список тегов и атрибутов, никаких
  внешних загрузок по умолчанию, картинки и файлы — только через реестр URL из У5 (та же защита, что
  сейчас у `m_registeredMessageFileUrls`).
- HTML портала поддерживается подмножеством: заголовки, списки, таблицы, цитаты, код, ссылки, картинки.
  Что не легло (произвольная вёрстка блоков сайтов, сложные письма) — виден честный обрезанный вид и
  кнопка «Открыть полностью» (браузер или У9, по решению владельца).

### 2.5. У5. Файлы

```cpp
// src/cloud/universal/file_transfer.h — вынос из CloudBackend
class FileTransfer : public QObject {
    Q_OBJECT
public:
    TransferId upload(const UploadTarget &target, const QString &localPath);   // чат, задача, папка диска…
    TransferId download(const FileRef &file, const DownloadTarget &target);
    void cancel(TransferId id);
    QUrl registerFileUrl(const FileRef &file);        // единственный способ получить URL для загрузки
signals:
    void progress(TransferId id, qint64 done, qint64 total);
    void finished(TransferId id, const FileRef &result);
    void failed(TransferId id, const QString &detail);
};

// src/core/universal/disk_source.h
class DiskSource : public QObject {
    Q_OBJECT
public:
    virtual void requestRoots() = 0;                                  // мой диск, общие, диски групп
    virtual void requestChildren(const QString &folderId, const QString &cursor) = 0;
    virtual void createFolder(const QString &parentId, const QString &name) = 0;
    virtual void rename(const QString &objectId, const QString &name) = 0;
    virtual void move(const QStringList &objectIds, const QString &toFolderId) = 0;
    virtual void trash(const QStringList &objectIds) = 0;
    virtual void requestVersions(const QString &fileId) = 0;
    virtual void requestExternalLink(const QString &fileId) = 0;
signals:
    void childrenLoaded(const QString &folderId, const QVector<DiskObject> &items, const QString &nextCursor);
    // …
};
```

`FileBrowser` = дерево корней + `RecordListView` (У1, статическая схема: имя, размер, изменён, кем) +
панель просмотра. Загрузчик чанками (`openUpload/uploadChunk/commitUpload`, cloud_backend.h:347–350) и
потоковое скачивание выносятся из `CloudBackend` без смены поведения; чат и задачи становятся клиентами
`FileTransfer`. Размер чанка и прочие существующие числа не меняются. Обобщение не ослабляет проверку
происхождения URL: URL выдаёт только `registerFileUrl`, привязка к ревизии аккаунта сохраняется.

### 2.6. У6. Медиа-звонок

См. раздел 5. Контракт фиксируется после проверки Ж-11.

### 2.7. У7. Меню и счётчики с портала

```cpp
// src/core/universal/portal_menu.h
struct PortalMenuItem { QString id; QString title; QString path; QString icon; QString counterKey; };

class PortalMenuSource : public QObject {
    Q_OBJECT
public:
    virtual void requestMenu() = 0;
signals:
    void menuLoaded(const QVector<PortalMenuItem> &items);
};
```

Рейл строится слиянием: порядок и видимость — с портала; пункт, у которого есть секция
(`SectionDescriptor::portalMenuIds`), открывает её; пункт без секции — «открыть в браузере» (или У9).
Источник JSON-меню у портала один — мобильный `mobile.Menu.getMenu` **[Ж-1]**; у настольного веба меню
приходит только в HTML страницы. Запасной путь — статическая карта «секция ↔ пункт» без порядка с портала.
Локальные настройки (скрыть, переставить) хранятся в `settingsScope()`.

Вид рейла при 20+ разделах — отдельное дизайн-решение владельца (группы, «Ещё», поиск по разделам).

### 2.8. У8. Рендер серверной разметки

Назначение: рисовать то, что портал уже описал данными, не кодируя каждый вид вручную.

```cpp
// src/core/universal/layout_node.h
struct LayoutNode {
    QString type;                   // "Text", "Link", "Money", "FileList", "Audio", "LineOfTextBlocks"…
    QJsonObject properties;
    QVector<LayoutNode> children;
    std::optional<LayoutAction> action;
};
struct LayoutAction {
    enum Kind { RunAjax, RunAjaxJson, RestBatch, Redirect, ShowMenu, Unsupported };
    Kind kind; QString name; QJsonObject params;
};

// src/ui/universal/layout_renderer.h
class LayoutRenderer {
public:
    void registerBlock(const QString &type, std::unique_ptr<LayoutBlockFactory> factory);
    QWidget *render(const LayoutNode &root, LayoutActionRunner &runner, QWidget *parent);
};
```

- Первое применение — CRM-таймлайн: разметка элемента `{header, body{logo, contentBlocks}, footer{buttons,
  menu}}` приходит и в настольном `crm.timeline.item.load`, и в pull `timeline_item_action`. Нужно
  порядка 20–30 типов блоков.
- Действия `RunAjaxAction`, `RunAjaxJsonAction`, `CallRestBatch` выполняет `LayoutActionRunner` через
  `PortalHttp`; `Redirect` — через `Navigator`. Действия `JsEvent`/`JsCode` нативно невыполнимы: кнопка
  остаётся видимой и открывает элемент в браузере. Неизвестный блок показывает свой текстовый запасной вид.
- Безопасность: исполнитель действий принимает только действия своего портала и только из разметки,
  пришедшей в ответе этого же портала; имя действия проверяется по списку разрешённых префиксов модуля.
- Второе применение (при разрешении владельца на `*mobile`): `EntityEditorDialect` — схема карточки целиком.

Жизнеспособность У8 решается проверками Ж-1 и Ж-9. Если разметка таймлайна в облаке не совпадает с
зеркалом исходников — таймлайн CRM делается вручную по типам дел, это дороже, но не блокирует остальное.

### 2.9. У9. Веб-хост — крайний случай

Правило владельца: только для собственного HTML-интерфейса приложения Маркета и для того, что нативно
невозможно. Кандидаты: редактор документов (OnlyOffice / Bitrix Docs), редактор блоков сайтов и БЗ,
дашборды BI (Superset), дизайнер бизнес-процессов, доски (холст), собственные страницы приложений.

```cpp
// src/webhost/web_host.h — отдельная необязательная библиотека bxwebhost
class WebHost : public QWidget {
    Q_OBJECT
public:
    static bool available();                           // собрано ли с веб-движком
    void open(const QUrl &portalUrl, const WebHostPolicy &policy);
signals:
    void navigationRequested(const NavTarget &target); // ссылка портала → нативный раздел
    void closedByPage();
};
```

- Зависимость — Qt WebEngine. Сейчас её нет (CMakeLists.txt:10), она заметно увеличивает дистрибутив и
  усложняет сборку под Windows. Поэтому: отдельная библиотека, сборочный флаг, при отсутствии —
  «открыть в браузере». Включать ли её вообще — решение владельца.
- Сессия: веб-хост получает куки текущей сессии портала; навигация заперта на происхождение портала и
  адреса, которые портал сам встраивает (редактор документов, приложение Маркета); остальное — в браузер.
- Профиль веб-хоста привязан к аккаунту и уничтожается при `resetAccount`.

### 2.10. Приложения Маркета и локальные приложения

Порядок поиска нативного пути, по убыванию предпочтения:

| Что делает приложение | Нативный путь | Модуль |
|---|---|---|
| Чат-бот с кнопками и командами | клавиатура бота под сообщением, команды | общая деталь «кнопки-клавиатуры» (та же, что у кнопок уведомлений, задача И10) |
| Хранит данные в смарт-процессах, списках, пользовательских полях | обычные список и карточка | У1 (диалекты A, B) |
| Встраивается в интерфейс портала (пункт меню, вкладка карточки, кнопка) | пункт рейла, вкладка `RecordCard`, кнопка действия — из описаний встраиваний | У7, `CardExtension` |
| Показывает собственный HTML | веб-хост на странице приложения портала | У9 |

Как веб-сессия получает список встраиваний текущего пользователя, не исследовано **[Ж-12]**.
Содержимое встраивания — почти всегда HTML приложения, поэтому нативной становится точка входа
(пункт, вкладка, кнопка), а содержимое открывается в У9.

### 2.11. Общие детали

- **Сетка времени** (`TimeGrid`): день и неделя с полосами, перетаскивание и растягивание интервалов.
  Пишется для Календаря, затем используется планировщиком занятости и доской Онлайн-записи.
- **Кнопки-клавиатуры** (`KeyboardButtons`): JSON клавиатуры бота (`COMMAND`, `COMMAND_PARAMS`, цвета) —
  для кнопок подтверждения в уведомлениях и для клавиатур ботов в чате.
- **Подавление эха** (`RequestEcho`): клиент шлёт `requestUid` с изменением и отбрасывает pull-событие
  со своим `requestUid`. Нужен Календарю, пригодится CRM.

## 3. Транспорт и реальное время

### 3.1. Ключи операций и таблица политик

Сейчас: закрытый `enum class OperationKind` (~105 значений, operations.h:7–111), одна таблица
`constexpr OperationSpec operations[]` (operations.cpp:21+), подсказки ошибок — `switch`
(operations.cpp:226–242). Таблица как единый реестр политик — хорошая идея, её сохраняем. Меняем то,
что enum закрыт и лежит в core.

```cpp
// src/core/operation_catalog.h
struct OperationSpec {
    QLatin1String prefix;           // "calendar-events:", уникален
    int idCount;
    RequestPolicy policy;           // политика обязательна, значения по умолчанию нет
    QLatin1String owner;            // moduleId; пусто — встроенные операции
    const char *errorHint;          // подсказка пользователю вместо switch
};

class OperationCatalog {
public:
    void add(const OperationSpec &spec);               // падает на дубле префикса
    const OperationSpec *parse(const QString &key, QStringList *ids = nullptr) const;  // самое длинное совпадение
    static QString key(const OperationSpec &spec, const QStringList &ids = {});
};
```

- Встроенная таблица `OperationKind` остаётся и загружается в каталог первой. Существующий код не меняется.
- Модуль объявляет свои операции константами в своём каталоге (`calendar_operations.h`) и регистрирует их
  в `registerOperations`. Центральный файл core больше не правится.
- Для сущностей на метаданных — параметризованные операции, а не вид на каждую сущность:
  `entity-schema:<домен>:<тип>`, `entity-list:<домен>:<тип>:<область>`, `entity-item:<домен>:<тип>:<id>`,
  `entity-save:…`, `board-columns:…`, `board-page:…`, `timeline:…`.
- Политики прежние (`Required`, `Optional`, `AccountScoped`, `NotifyAccountChange`); `HistorySnapshot` и
  `HistoryRead` остаются частностью чата. Рекомендация по умолчанию для новых модулей: чтение — `Required`
  с проверкой свежести через `RequestGeneration`; изменения — `AccountScoped`; фоновые счётчики и
  превью — `Optional`.
- `tests/tst_operations.cpp` расширяется: уникальность префиксов по всем зарегистрированным модулям,
  у каждой операции есть владелец и подсказка.
- Новых повторов и таймаутов каталог не вводит. Существующие ограничения `PortalHttp` — `maxRequests=12`,
  `maxResponse=2 MiB` (portal_http.h:115–116) — действуют и на новые разделы; где их не хватает — **[лимит]**.

### 3.2. Чистка PortalHttp и PortalSession

Мелкие правки, которые убирают утечку доменов в транспорт:

- `componentAction` теряет значение по умолчанию `bitrix:tasks.kanban` (portal_http.h:86) — компонент
  называется явно.
- `PortalSession::isCurrentResponse(OperationKind, …)` (portal_http.h:33) переходит на `ParsedOperation` и
  диспетчер по владельцу.
- `isCurrentHistory(bool task, …)` и `retryHistory(…)` остаются как есть: это чат, его не трогаем.
- Добавляется `restBatch(commands, operation, handler)` — обёртка над `/rest/batch.json`, сейчас она
  собрана вручную в `notifications_service.cpp:436`.

### 3.3. Маршрутизатор pull

Сейчас `PullChannel::handlePullEvent` (pull_channel.cpp:~260–296) — if-цепочка по `module_id` с четырьмя
типизированными сигналами; события `calendar`, `crm`, `disk`, `socialnetwork`, `main` молча отбрасываются.

```cpp
// src/cloud/pull_router.h
struct PullEvent { QString module; QString command; QJsonObject params; QJsonObject extra; QString messageId; };

class PullRouter {
public:
    using Handler = std::function<void(const PullEvent &)>;
    void subscribe(QLatin1String module, Handler handler);                      // все команды модуля
    void subscribe(QLatin1String module, QLatin1String command, Handler handler);
    void dispatch(const PullEvent &event);
};
```

Таблица маршрутов (цель). Жирным — то, что уже работает и становится первыми подписчиками без смены логики.

| `module_id` | Команды | Кто подписан | Что делает |
|---|---|---|---|
| **pull** | служебные | `PullChannel` | как сейчас |
| **im** | сообщения, уведомления | `ChatsService`, `NotificationsService` | как сейчас |
| **im / call** | приглашение, завершение | звонки | как сейчас; позже У6 |
| **tasks** | `task_*`, `comment_*`, `stage_change`… | `TasksService`, `ProjectsService`; позже `CloudScrum` | как сейчас + скрам |
| **online** | присутствие | `PeopleDirectory` | как сейчас; нужен Сотрудникам |
| main | `user_counter`, `rating_vote` | `CounterHub`, У3 | счётчики меню, лайки **[Ж-3]** |
| calendar | `edit_event`, `delete_event`, `set_meeting_status`, `edit_section`, `delete_section`, `change_section_*`, `hidden_sections_updated`, `update_user_counters`, `*_room` | `CloudCalendar` | перечитать видимый диапазон, счётчик приглашений |
| crm | `CRM_KANBANUPDATED_*`, `timeline_item_action`, категории, счётчики | `CloudCrm` | канбан, таймлайн, счётчики (нужны подписки, 3.4) |
| socialnetwork | `workgroup_*`, `user_counter`, `space_*` | `ProjectsService`, `CloudFeed` | список проектов, счётчик ленты |
| booking | `booking*`, `resource*`, `waitListItem*`, `countersUpdated` | `CloudBooking` | доска записи |
| humanresources | не перечислены | `CloudEmployees` | структура **[Ж-4]** |
| disk | общих событий изменения файлов не найдено | — | опрос или ручное обновление **[Ж-6]**, **[лимит]** |
| mail | не найдены | `CloudMail` | новые письма **[Ж-10]**; иначе опрос **[лимит]** |

Общий приём обработки для новых модулей: событие помечает область «грязной»; если область видима —
перечитывается, иначе перечитается при входе. Точечная правка модели по содержимому события — вторая
очередь, только где это заметно для пользователя. Слияние частых событий в один запрос требует
задержки — **[лимит]**.

### 3.4. Подписки (pull.watch)

Многие события приходят только «наблюдающим» тег. Подписку ставит **сервер** в момент загрузки данных
определённым действием; `pull.watch.extend{TAGS}` только продлевает уже существующие подписки.
Следствие для архитектуры: способ загрузки данных и реальное время связаны.

```cpp
// src/cloud/pull_watches.h
class PullWatches {
public:
    WatchHandle hold(const QString &tag, std::function<void()> resubscribe);  // RAII: отпустили — не продлеваем
    void reset();
private:
    void extend();     // pull.watch.extend по всем удерживаемым тегам; ответ tag→false → resubscribe()
};
```

- Модуль, загрузивший данные «подписывающим» действием (`crmmobile.Kanban.loadItems`,
  `crmmobile.Timeline.loadTimeline`, `calendar…updatePlanner`), берёт `WatchHandle` на вернувшийся тег и
  держит его, пока вид открыт.
- Период продления: веб делает это раз в 29 минут. Число клиенту нужно — **[лимит]**.
- После переподключения сокета и после отказа продления модуль перезагружает данные тем же действием.
- Если владелец не разрешит внутренние `*mobile`-действия, у CRM-канбана может не оказаться
  документированного способа подписаться. Тогда — обновление при входе, по кнопке и опросом **[Ж-9]**,
  **[лимит]**.

### 3.5. Сессионный REST или ajax: правила выбора

Оба канала работают с веб-сессией; в репозитории оба уже используются. Правила по порядку:

1. Есть ajax-действие, которым пользуется сам веб-интерфейс, и оно отдаёт JSON — берём его. Только там
   полный набор: режимы повторяющихся событий, права по записи, коды отказов, эхо `requestUid`,
   подписки pull.
2. Действие отдаёт HTML компонента (`crm.item.getEditor`, `livefeed.getNextPage`,
   `calendareventviewform.getFilesView`) — не используем. HTML не разбираем: табель рабочего времени
   (п. 20 рейтинга) показал, что это ломается при смене вёрстки.
3. Нет JSON-ajax, но есть документированный REST — берём сессионный REST (`/rest/<метод>.json` + `sessid`).
   Это основной канал для CRM (`crm.item.*` — те же контроллеры), диска, `log.blogpost.*`, `im.chat.calendar.*`.
4. Есть REST v3 для модуля и сессия его принимает **[Ж-1]** — для новых модулей предпочитаем v3: единый
   синтаксис фильтров и описание полей (`*.field.list`), это прямой вход диалекта D.
5. Внутренние `*mobile`-контроллеры (ajax) — только с явного разрешения владельца и только там, где они
   дают то, чего нет иначе: готовую схему карточки, права, подписки, меню. Не документированы, меняются
   с релизами: декодер обязан терпеть отсутствие полей, раздел — деградировать до «открыть в браузере».
6. Несколько чтений на один экран — `batch`.

Выбор по каждому разделу записан в таблице раздела 4 и подтверждается проверкой Ж-N до начала работ.

### 3.6. Культура портала

`PortalCulture` — один помощник форматов: дата и дата-время в формате сайта (сейчас `dd.MM.yyyy` зашито в
cloud_worktime.cpp:571, 617), часовой пояс пользователя, первый день недели. Читается один раз после входа,
сбрасывается с аккаунтом. Потребители: Календарь, рабочее время, фильтры дат в У1. Для отрисовки
предпочитаются поля `*_TS_UTC`, формат сайта — только для отправки.

## 4. Разделы: модули, особые части, источник API, что проверить

| Раздел | Универсальные модули | Особые части | Источник API | Риски и проверки |
|---|---|---|---|---|
| **Календарь** | `EntityPicker`, У4 (описание), У5 (вложения), У3 (комментарии — позже), `KeyboardButtons` (приглашения) | сетки день/неделя/месяц (`TimeGrid`), список, боковая панель календарей, редактор повторения, планировщик занятости, форма события | ajax `calendar.api.calendarajax.*`, `calendarentryajax.*`, `calendareventviewform.getCalendarViewSliderParams`, `locationajax.*`; REST `im.chat.calendar.*`, `im.notify.confirm` | **Ж-2**: имена действий в облаке, значения `recursionMode`, формат дат, кодировки полей, хранение скрытых календарей, кнопка «Чат» события, ключи счётчиков, приходит ли `edit_event` без подписки. Комментарии события отдаются HTML — нужен путь через форум |
| **Сотрудники** | У1 (статическая схема: список, фильтры, карточка профиля), `EntityPicker` | дерево структуры компании, форма приглашения, списки «Приглашены» / «Ждут подтверждения» | REST `user.get`, `user.search`, `department.get`; ajax `humanresources.api.Structure.*`, `…Node.*`, `…Node.Member.*`; REST v3 `humanresources.*`; `intranetmobile.Employees.*` (установленные приложения, повторное приглашение) | **Ж-4**: где брать «установлены мобильное и десктоп», двухфакторную, отпуск; действие приглашения в вебе; pull `humanresources`; права на чужие поля |
| **Скрам** | У2 (доска спринта), У1 (бэклог, эпики — диалект C через `getFields`), карточка задачи (есть) | планирование: бэклог ↔ спринты перетаскиванием, оценки, старт и завершение спринта, эпики | REST `tasks.api.scrum.backlog.*`, `.sprint.*`, `.kanban.*`, `.task.*`, `.epic.*`; pull `tasks` | **Ж-5**: сессионный доступ к `tasks.api.scrum.*`; чем веб грузит доску (компонент `bitrix:tasks.scrum`?); порядок элементов в бэклоге; pull при переносах |
| **Диск** | У5 (`FileTransfer`, `DiskSource`, `FileBrowser`), У1 (список), У3 (комментарии к файлу) | просмотр файлов (картинки, видео, PDF, текст), диалог публичной ссылки, корзина | REST `disk.storage.*`, `disk.folder.*`, `disk.file.*`; ajax `disk.api.*`; `diskmobile.Folder.getChildren`, `.Recent.*`, `.Shared.*` | **Ж-6**: «Недавние» и «Доступные мне» без `diskmobile`; права по объекту; версии; pull нет → опрос **[лимит]**; большие папки и `maxResponse` **[лимит]** |
| **Документы** | У5, У1 (список документов) | открытие редактора | `disk/controller/onlyoffice`, `documentservice` — веб-редактор | Редактирование нативно невозможно: браузер или У9 (решение владельца). Нативно — список, просмотр, скачивание, создание пустого документа |
| **Лента** | У3 (посты и комментарии), У4 (тело поста), У5 (вложения), `EntityPicker` (кому адресовано) | композер поста с адресатами, объявления («важное», прочитано), закрепление, избранное | REST `log.blogpost.get/add/update/delete`, `log.blogcomment.*`; ajax `socialnetwork.api.livefeed.*` (мутации: закрепить, избранное, подписка); `main.rating.*`; pull `main/rating_vote`, счётчики | **Ж-7** — самое слабое место: веб-лента отдаёт HTML; лайкам нужен подписанный ключ из HTML; покрывает ли `log.blogpost.get` все виды записей ленты (задачи, события, CRM); объявления. Возможный итог: лайки только на чтение |
| **База знаний** | У4 (просмотр, оглавление, редактор), У3 (комментарии), У1 (список баз и страниц) | навигация по дереву страниц | REST `landing.site.getList` (`TYPE=KNOWLEDGE/GROUP`), `landing.landing.getList`, `landing.block.getList`; БЗ 2.0 — REST v3 | **Ж-8**: формат данных БЗ 2.0; блоки старой БЗ — произвольный HTML: чтение через У4 с потерями; редактор блоков — У9 |
| **CRM**: лиды, сделки, контакты, компании, предложения, счета | У1 (A+B, раскладка F или E), У2 (воронки, суммы), У3+У8 (таймлайн), У5, `EntityPicker` | товарные строки (цены, налоги, скидки, выбор из каталога), смена воронки, обязательные поля стадии, реквизиты, фильтры и пресеты | REST/ajax `crm.item.*`, `crm.item.fields`, `crm.item.details.configuration.*`, `crm.type.*`, `crm.category.*`, `crm.status.list`, `crm.timeline.*`, `crm.item.productrow.*`; `crmmobile.Kanban.*`, `.EntityDetails.*`, `.Timeline.*` | **Ж-9**: есть ли `items` у списочных полей; права по записи без `crmmobile`; подписка pull без `crmmobile`; совпадение разметки таймлайна; пресеты фильтров; счётчики |
| **Смарт-процессы** | то же, что CRM, без отдельного кода: тип и флаги из `crm.type.list` включают блоки | — | то же | Проверка на реальном смарт-процессе с пользовательскими полями всех типов |
| **Складской учёт** | У1 (диалект C; карточка документа — E) | проведение и отмена документа, товарные строки документа, остатки по складам | `catalog.product.*`, `catalog.document.*`, `catalog.storeproduct.*`, `catalog.section.*`; `catalogmobile.StoreDocument*` | **Ж-9б**: сессионный доступ, действие проведения, права |
| **Онлайн-запись** | У1 (ресурсы, записи, лист ожидания), `TimeGrid` (доска по ресурсам) | доска «ресурсы × время», подбор слотов, клиент из CRM | REST `booking.v1.*`; ajax `booking.api_v1.*`; pull `booking` | **Ж-9в**: формат слотов, права, сообщения клиенту |
| **Почта** | У1 (список писем, статическая схема), У5 (вложения), У4 (тело), `EntityPicker` (адресаты) | ящики и папки, цепочки, композер письма (от кого, копии, подпись, цитата), привязка к CRM | ajax `mail.api.messagelist.*`, `.message.*`, `.composeform`, `.draft`, `.label`, `.attachment`; REST v3 mail | **Ж-10**: формы запросов (зеркало без `mailmobile`); события новых писем; тело — произвольный HTML: нативный рендер с потерями или У9 (решение владельца); размер тела и `maxResponse` **[лимит]** |
| **Звонки, видеоконференции** | У6 | окно звонка, выбор устройств, демонстрация экрана | ajax `call.Call.*`, `call.Conference.*`, `im.conference.*`; pull `im`/`call`; SFU `*.webrtc.bitrix.info` | **Ж-11**: протокол SFU (совместим ли с LiveKit). См. раздел 5 |
| **Маркетинг** | У1 (рассылки, сегменты — если есть JSON-методы) | редактор письма и сегмента | не исследовано | **Ж-13**; вероятно список нативно, редакторы — У9 |
| **Сайты и Магазины** | У1 (список сайтов и страниц; заказы — диалект C `sale.*`) | редактор блоков | `landing.site.*`, `landing.landing.*`, `sale.*` | Редактор — У9. Заказы магазина ложатся в У1 |
| **Автоматизация** | У1 + E (мои задания бизнес-процессов, запуск процесса) | — | `bizprocmobile` (формы EntityEditor), `bizproc.*` | Дизайнер роботов и процессов — У9. **Ж-13** |
| **BI Конструктор** | У1 (список дашбордов) | — | `biconnectormobile.Dashboard.*` | Сам дашборд (Superset) — только У9 |
| **Доски** | У1 (список досок) | — | не исследовано | Холст — веб-приложение, только У9 |
| **Подпись** | У1 (список документов), У5 | подписание | `signmobile` | **Ж-13**: возможно ли подписать нативно |
| **AI-агенты, Коворк/Код** | чат (уже есть), `KeyboardButtons` | — | боты im | Настройка агентов — У9; общение — обычный чат |
| **Приложения Маркета** | У1, У7, `KeyboardButtons`, У9 | — | встраивания, боты | **Ж-12**. См. 2.10 |
| **Мой тариф, Настройки** | У1 (просмотр) | — | не исследовано | Низкий приоритет; изменение настроек — браузер |

## 5. Звонки и видео

Текущее состояние: баннер входящего, звук, «Ответить в браузере» (incoming_call_presenter.cpp:32–99).
Медийного стека нет. Что известно о портале: провайдер `Bitrix` выдаёт клиенту пару `{endpoint, jwt}`
через балансировщик; медиа — SFU поверх WebRTC на `*.webrtc.bitrix.info`, порты 443, 7881, UDP; порт 7881 —
порт по умолчанию LiveKit, отсюда гипотеза о совместимости. Публичного SDK звонков нет. Старые провайдеры —
P2P (`Plain`) и Voximplant.

| Вариант | Что это | Стоимость | Плюсы | Минусы |
|---|---|---|---|---|
| А. Браузер (как сейчас) | входящий — баннер, ответ и исходящий — в браузере | 0 | работает, полный функционал портала | звонок вне клиента |
| Б. Веб-хост | окно звонка — страница портала в У9 | M–L, плюс стоимость самой У9 | функционал портала целиком и сразу: группы, запись, демонстрация; протокол не наш | зависимость WebEngine; сборка с кодеками; захват экрана под Wayland; интерфейс не нативный — противоречит духу решения, допустим только как «невозможно иначе» |
| В. Нативно через клиентский SDK LiveKit | сигнализация — `call.Call.*` + pull (частично уже есть), медиа — готовый SDK (внутри libwebrtc: кодеки, эхоподавление, устройства) | L–XL: 1:1 аудио/видео → группы → демонстрация экрана → конференции по ссылке | нативное окно; без веб-движка | работает, только если SFU действительно совместим и принимает сторонний клиент; SDK для C++ молод; сборка под Windows; портал может сменить протокол без предупреждения |
| Г. Нативно на голом libwebrtc + своя сигнализация SFU | полностью свой клиент | XL+ | независимость от SDK | обратная разработка закрытого протокола; сопровождение сборки libwebrtc; не рекомендуется |

Рекомендация:

1. Сейчас остаётся А — он уже сделан.
2. Короткая проверка Ж-11 (задача З0): снять обмен веб-клиента на тестовом звонке, попробовать подключиться
   к выданному `endpoint` с выданным `jwt` штатным клиентом LiveKit.
3. Совместим — идём по В, начиная с 1:1 аудио. Не совместим — выбор между А навсегда и Б; это решение
   владельца, потому что Б нарушает «веб-вид только для невозможного» лишь формально: нативно звонок
   тогда действительно невозможен за разумную цену.
4. Телефония (SIP/АТС) остаётся вне плана, как в `feature-gap.md`.

Контракт У6 (`CallSession`: войти, выйти, микрофон, камера, экран, участники, состояние) фиксируется после
Ж-11, чтобы не проектировать под непроверенный стек.

## 6. Дорожная карта

Размер каждой задачи — 1–3 дня исполнителя, одна задача — один проверяемый дифф. Одновременно не больше
трёх исполнителей, каждый в своём рабочем дереве. Все задачи с поведением — по TDD.

### 6.0. Проверки на живом портале

Проверку делает только владелец в DevTools своего портала по `docs/portal-checks.md`. Результат: присланная
владельцем структура запросов и ответов (по ней пишутся заглушки тестов) и строка «подтверждено / иначе: …» в
этом документе.

| № | Что проверяем | Для чего | Блокирует |
|---|---|---|---|
| Ж-1 | Сессионный REST v3; вызываются ли `*mobile`-контроллеры (`mobile.Menu.getMenu`, `crmmobile.Kanban.loadItems`, `intranetmobile.Employees.getUserList`, `diskmobile.Folder.getChildren`) из настольной сессии | выбор канала, диалекты D и E, У7, У8 | У7, У8, выбор источников в фазах 3–8 |
| Ж-2 | Календарь: девять вопросов из исследования (имена действий, `recursionMode`, формат дат, кодировки, скрытые календари, чат события, счётчики, pull без подписки, вложения) | Календарь | К1–К8 |
| Ж-3 | Pull: какие модули приходят в личный канал без подписок; `main/user_counter`; `pull.watch.extend` | маршрутизатор, счётчики, подписки | И5, И6 |
| Ж-4 | Сотрудники: поля профиля, признаки приложений и 2FA, отсутствия, приглашение, pull структуры | Сотрудники | С1–С4 |
| Ж-5 | Скрам: доступ к `tasks.api.scrum.*`, загрузка доски, порядок, pull | Скрам | Ск1–Ск4 |
| Ж-6 | Диск: корни, «Недавние», «Доступные мне», права, версии, события | Диск | Д1–Д4 |
| Ж-7 | Лента: полнота `log.blogpost.*`, подписанный ключ лайка, объявления, адресаты | Лента | Л1–Л4 |
| Ж-8 | База знаний: формат БЗ 2.0 и блоков старой БЗ | БЗ | БЗ1–БЗ3 |
| Ж-9 | CRM: `items` списочных полей, права, подписки pull, разметка таймлайна, пресеты, счётчики; б — Склад; в — Онлайн-запись | семейство CRM | Ц1–Ц9 |
| Ж-10 | Почта: формы запросов `mail.api.*`, события, вложения | Почта | П1–П4 |
| Ж-11 | Звонки: протокол SFU | У6 | З1+ |
| Ж-12 | Приложения: как сессия получает встраивания; клавиатуры ботов в `im.v2` | Маркет | М2 |
| Ж-13 | Хвост: Маркетинг, Автоматизация, Подпись — есть ли JSON-методы | хвост | Х1+ |

Ж-1, Ж-2, Ж-3 нужны сразу. Остальные — перед своей фазой.

### 6.1. Фаза 1. Инфраструктура

| № | Задача | Зависит | Дни |
|---|---|---|---|
| И1 | `Section`, `SectionDescriptor`, `SectionRegistry`; обёртки четырёх панелей; `MainWindow` строит рейл, стек, обновление, сброс, ошибки, клавиши циклом; строковые идентификаторы. Приёмка — `tst_ui_shell` и остальные UI-тесты без изменений поведения | — | 2–3 |
| И2 | `CloudModule`, `CloudModuleHost`, список модулей в `CloudBackend`; сброс и ошибки циклом; `m_activeSection` → видимые области (`Backend::setVisibleAreas`); отдельная библиотека `bxcloud` | И1 | 2–3 |
| И3 | `DomainApi`, `DomainRegistry`, `Backend::domains()`; пилот: «Рабочее время» → `WorktimeApi` + `CloudWorktime` + демо; из `Backend` уходят его методы и сигналы | И1, И2 | 2–3 |
| И4 | `OperationCatalog`: регистрация операций модулями, подсказки из каталога, диспетчер `isCurrentResponse` по владельцу, `RequestGeneration`; `componentAction` без компонента по умолчанию; `restBatch` | И2 | 2 |
| И5 | `PullRouter`: существующие ветки — подписчики; `PullWatches` (продление — после решения по периоду) | И2, Ж-3 | 2 |
| И6 | `CounterHub`; бейджи рейла по ключам; источник `main/user_counter` | И1, И5, Ж-3 | 1–2 |
| И7 | `NavTarget`, `LinkResolver`, `Navigator`; `openPortalTarget` и `NotificationTargetKind` переведены на распознаватели | И1 | 1–2 |
| И8 | Тесты: табличные маршруты и общее удержание в `CloudFixture`; каркас теста секции; заглушки ответов по структуре из проверок владельца | И2 | 2 |
| И9 | `PortalCulture`: формат дат, пояс, первый день недели; рабочее время переведено на него | И2, Ж-2 | 1 |
| И10 | Кнопки уведомлений: разбор `notify_buttons` и pull `buttons`, общий `KeyboardButtons`, выполнение `im.notify.confirm`. От новой инфраструктуры не зависит, можно начинать сразу | — | 1–2 |
| И11 | Тема: токены цветов и радиусов, общие классы виджетов универсальных модулей вместо селекторов по `objectName` на раздел | И1 | 1 |

Параллельность: И1 → (И2, И7, И11) → (И3, И4, И5, И8, И9) → И6. И10 — в любой момент.

### 6.2. Фаза 2. Календарь

| № | Задача | Зависит | Дни |
|---|---|---|---|
| К1 | Домен и данные на чтение: `CalendarApi`, `CloudCalendar`; календари (`getSectionList`), события диапазона (`loadEntries`), чужие календари (`getTrackingSections`); модели события и календаря, ключ `(PARENT_ID или ID, начало экземпляра)`; демо; тесты на снятых ответах | И3, И4, И8, И9, Ж-2 | 3 |
| К2 | `TimeGrid` и виды «День», «Неделя»: полосы, события на весь день, наложения; секция в рейле | К1, И1 | 3 |
| К3 | Вид «Месяц» и вид «Список» (подгрузка в прошлое и будущее) | К2 | 2–3 |
| К4 | Боковая панель: календари с цветами, показать/скрыть, чужие календари через поиск людей (`setTrackingSections`), создание, переименование и удаление календаря | К1 | 2 |
| К5 | Карточка события: время, повторение, место, описание (У4-зачаток — существующий рендер), участники по статусам, вложения; «Принять / Отклонить / Возможно» с выбором «только это / все»; свои напоминания; «Открыть чат» | К1, И10 | 3 |
| К6 | Форма создания и правки: поля, участники (`EntityPicker`, вынос из `TaskPeopleInput`), весь день, пояс, напоминания, календарь, цвет, важность, приватность, место и переговорные; коды отказов (занят участник, занята переговорная) | К5 | 3 |
| К7 | Повторение и удаление: редактор правила (частота, интервал, дни, до даты / N раз), режимы «это / это и следующие / все» для правки и удаления; перетаскивание и растягивание в сетке (`moveEvent`) | К6, К2 | 3 |
| К8 | Реальное время: подписчик `calendar`, перечитывание видимого диапазона, календари, счётчик приглашений в рейле, подавление эха `requestUid` | К1, И5, И6 | 2 |
| К9 | Занятость: планировщик (`updatePlanner`) в форме, переговорные, «первое свободное время»; встреча из чата (`im.chat.calendar.prepare` → форма с участниками и `chat_id`) | К6, К2 | 3 |
| К10 | Вложения события (загрузка) и комментарии события — после У5.1 и У3.1 | К6, У5.1, У3.1 | 2 |

Параллельность: К1 → (К2, К4, К5, К8) → (К3, К6) → (К7, К9).

### 6.3. Фаза 3. У1 и Сотрудники

| № | Задача | Зависит | Дни |
|---|---|---|---|
| У1.1 | Модель: `FieldType`, `FieldDescriptor`, `FieldValue`, `EntitySchema`, `Record`, `RecordPatch`, `RecordSource`, `StaticSchema`, `MemoryRecordSource` | И3 | 2 |
| У1.2 | `RecordListView`: модель, колонки, отрисовщики ячеек по типам, сортировка, поиск, подгрузка по курсору | У1.1, И11 | 3 |
| У1.3 | `RecordCard` (просмотр) и `CardLayout`; `CardExtension` | У1.1 | 2 |
| У1.4 | Правка: `FieldEditorFactory`, редакторы базовых типов, людей, списка, привязки (вынос из `Task*`-виджетов), `RecordPatch`, ошибки по полям | У1.3 | 3 |
| У1.5 | Фильтры списка по `filterable`, сохранённые фильтры локально | У1.2 | 2 |
| С1 | Сотрудники: домен, список и поиск, фильтры (подразделение, онлайн, отсутствует), колонки из статической схемы | У1.2, Ж-4 | 2–3 |
| С2 | Профиль сотрудника (закрывает п. 8 рейтинга): карточка, контакты, написать, позвонить, присутствие; переход из чата и упоминаний через `Navigator` | У1.3, С1, И7 | 2 |
| С3 | Структура компании: дерево подразделений, руководители, состав; переход к списку | С1 | 2–3 |
| С4 | Приглашение сотрудников, списки «Приглашены» и «Ждут подтверждения», повторное приглашение | С1, У1.4 | 2 |

### 6.4. Фаза 4. У2 и Скрам

| № | Задача | Зависит | Дни |
|---|---|---|---|
| У2.1 | `BoardSource`, `BoardCard`, `BoardColumn`; `BoardWidget` и отрисовщик карточки переведены на них; `TaskBoardSource` поверх `ProjectsService`. Приёмка — `tst_ui_projects`, `tst_cloud_projects` без изменений ожиданий | И3 | 3 |
| У2.2 | Счётчик и сумма в заголовке колонки, асинхронный отказ переноса, `moveNeedsFields`, `MemoryBoardSource` | У2.1 | 2 |
| Ск1 | Домен Скрама: бэклог, спринты, эпики, оценки; чтение | И3, Ж-5 | 2–3 |
| Ск2 | Вид планирования: бэклог и спринты, перетаскивание между ними, оценки, быстрое создание | Ск1 | 3 |
| Ск3 | Доска активного спринта на У2; стадии спринта | Ск1, У2.2 | 2 |
| Ск4 | Старт и завершение спринта, эпики (список и карточка на У1), pull `tasks` для скрама | Ск2, Ск3, У1.3 | 2–3 |

### 6.5. Фаза 5. У5, Диск и Документы

| № | Задача | Зависит | Дни |
|---|---|---|---|
| У5.1 | `FileTransfer`: вынос загрузки и скачивания из `CloudBackend`, чат и задачи — клиенты; поведение и числа без изменений | И2 | 3 |
| У5.2 | `DiskSource`, `CloudDisk`: корни, содержимое папки, права по объекту | У5.1, Ж-6 | 2–3 |
| Д1 | `FileBrowser`: дерево, список на У1, навигация, поиск; «Мой диск», общие, диски групп (вкладка «Файлы» проекта переходит на него) | У5.2, У1.2 | 3 |
| Д2 | Действия: загрузка в папку (в том числе перетаскиванием), новая папка, переименование, перенос, копия, корзина и восстановление | Д1 | 2–3 |
| Д3 | Просмотр файла, версии, публичная ссылка, «Недавние» и «Доступные мне» | Д1 | 2–3 |
| Д4 | Документы: список, создание, просмотр; редактирование — браузер или У9 по решению владельца | Д1 | 1–2 |

### 6.6. Фаза 6. У4, У3 и Лента

| № | Задача | Зависит | Дни |
|---|---|---|---|
| У4.1 | Общий `RichDocument`: перенос `task_description/*`, `SafeDocument` как единые ворота, HTML-подмножество, картинки через реестр URL | У5.1 | 3 |
| У4.2 | Редактор: панель форматирования, вставка картинок и файлов, упоминания; оглавление, таблицы | У4.1 | 3 |
| У3.1 | `TimelineSource`, `TimelineView`: строки комментариев на общих отрисовщиках, композер, реакции, подгрузка; `MemoryTimelineSource`; `ForumCommentsSource` | У4.1 | 3 |
| Л1 | Лента на чтение: посты, вложения, адресаты, счётчик | У3.1, Ж-7 | 2–3 |
| Л2 | Комментарии и создание поста с адресатами | Л1, У4.2 | 2–3 |
| Л3 | «Нравится» и реакции, закрепление, избранное, подписка — в объёме, который подтвердит Ж-7 | Л1 | 2 |
| Л4 | Объявления и «прочитано», pull и счётчики | Л1, И6 | 2 |

### 6.7. Фаза 7. База знаний

| № | Задача | Зависит | Дни |
|---|---|---|---|
| БЗ1 | Список баз и дерево страниц | У1.2, Ж-8 | 2 |
| БЗ2 | Чтение статьи: У4 с оглавлением, комментарии на У3 | БЗ1, У4.2, У3.1 | 2–3 |
| БЗ3 | Правка: нативно, если формат БЗ 2.0 структурный; иначе У9 | БЗ2, Ж-8 | 2–3 |

### 6.8. Фаза 8. Семейство CRM

| № | Задача | Зависит | Дни |
|---|---|---|---|
| Ц1 | `CrmFieldDialect` (A) + `UserFieldDialect` (B) + справочники; `CrmItemSource : RecordSource`; тесты на снятых схемах | У1.1, Ж-9 | 3 |
| Ц2 | Раздел CRM: типы (`crm.type.list`), воронки, список элементов на У1 с фильтрами | Ц1, У1.5 | 2–3 |
| Ц3 | Карточка: раскладка F (или E), просмотр и правка, клиент, наблюдатели, обязательные поля | Ц1, У1.4 | 3 |
| Ц4 | Канбан: `CrmBoardSource`, суммы, обязательные поля стадии, финальные стадии, смена воронки; pull и подписки | Ц1, У2.2, И5 | 3 |
| У8.1 | `LayoutNode`, `LayoutRenderer`, базовые блоки (текст, ссылка, дата, деньги, клиент, файлы, заметка, изменение значения), `LayoutActionRunner` | У3.1, Ж-9 | 3 |
| Ц5 | Таймлайн: `CrmTimelineSource`, потоки «запланировано / закреплено / история», комментарий, дело, pull `timeline_item_action` | У8.1, Ц3 | 3 |
| У8.2 | Остальные блоки: аудио звонка, письмо, сообщение чата, раскрывающиеся списки, меню действий | Ц5 | 2–3 |
| Ц6 | Товарные строки (особая часть): таблица, цены, скидки, налоги, выбор из каталога | Ц3 | 3 |
| Ц7 | Смарт-процессы: проверка и доводка на типах с разными флагами и полями; счётчики CRM в рейле | Ц2–Ц5 | 2 |
| Ц8 | Складской учёт: `RestViewDialect` (C), товары и документы списком, карточка документа, проведение | У1.4, Ж-9б | 3 |
| Ц9 | Онлайн-запись: ресурсы и записи на У1, доска «ресурсы × время» на `TimeGrid`, слоты | У1.4, К2, Ж-9в | 3 |

### 6.9. Фаза 9. Почта

| № | Задача | Зависит | Дни |
|---|---|---|---|
| П1 | Домен, ящики и папки, список писем на У1, счётчики | У1.2, Ж-10 | 3 |
| П2 | Чтение письма: тело через У4 (внешние ресурсы выключены, включение по кнопке), вложения, цепочка | П1, У4.1, У5.1 | 3 |
| П3 | Композер: ответ, пересылка, адресаты, подпись, цитата, вложения, черновики | П2, У4.2 | 3 |
| П4 | Действия (прочитано, папка, удалить, спам), реальное время или опрос, привязка к CRM | П1, Ц3 | 2 |

### 6.10. Фаза 10. Звонки

| № | Задача | Зависит | Дни |
|---|---|---|---|
| З0 | Проверка Ж-11 и отчёт с рекомендацией | — | 2–3 |
| З1 | (вариант В) сборка с SDK, вход в 1:1 аудиозвонок, устройства | З0, решение владельца | 3 |
| З2 | Видео, окно звонка, исходящий звонок из чата | З1 | 3 |
| З3 | Групповые звонки, демонстрация экрана | З2 | 3 |
| З4 | Видеоконференции: список, вход по ссылке | З3 | 2–3 |

При варианте Б вместо З1–З4: окно звонка на У9 (2–3 дня после В1).

### 6.11. Фаза 11. Меню портала, веб-хост, хвост

| № | Задача | Зависит | Дни |
|---|---|---|---|
| М1 | У7: меню с портала, слияние с реестром секций, «открыть в браузере» для остального, локальный порядок и скрытие; вид рейла для 20+ разделов | И1, И6, Ж-1, решение по виду рейла | 3 |
| В1 | У9: библиотека `bxwebhost`, сессия, запирание навигации, профиль по аккаунту, сборочный флаг | решение владельца | 3 |
| М2 | Приложения: клавиатуры ботов в чате, встраивания как пункты и вкладки, страницы приложений в У9 | В1, М1, Ж-12 | 3 |
| Х1 | Автоматизация: мои задания бизнес-процессов и запуск (формы E) | У1.4, Ж-13 | 2–3 |
| Х2 | Сайты и Магазины: списки сайтов и страниц, заказы (диалект C) | Ц8 | 2–3 |
| Х3 | BI, Доски, Маркетинг, Подпись, AI-агенты: списки нативно, содержимое — по результатам Ж-13 (У1 или У9) | У1.2, В1 | по 1–2 на раздел |
| Х4 | Мой тариф, Настройки: просмотр | У1.3 | 1–2 |

М1 можно сделать раньше — сразу после Календаря, если владельцу важен порядок разделов как на портале.
В1 можно поднять к фазе 5, если владелец решит редактировать документы внутри клиента.

### 6.12. Сводка зависимостей

```
Ж-1, Ж-2, Ж-3
   └─ И1 → И2 → И3, И4, И5, И8, И9 → И6        (И7, И10, И11 — сбоку)
        └─ Календарь К1…К9
        └─ У1.1…У1.5 → Сотрудники
        └─ У2.1, У2.2 → Скрам
        └─ У5.1, У5.2 → Диск, Документы
        └─ У4.1, У4.2, У3.1 → Лента → База знаний
        └─ У1 + У2 + У3 + У8 → CRM → Смарт-процессы, Склад, Онлайн-запись
        └─ У1 + У4 + У5 → Почта
        └─ З0 → звонки
        └─ М1, В1 → Маркет и хвост
```

После фазы 1 и У1.1 фазы 3–5 можно вести параллельно разными исполнителями: они пересекаются только в
общих модулях, а общие модули идут первыми задачами своих фаз.

## 7. Риски и решения владельца

### 7.1. Риски

| Риск | Чем грозит | Что делаем |
|---|---|---|
| Внутренние ajax-действия и `*mobile`-контроллеры меняются с релизами облака | раздел перестаёт работать без предупреждения | декодеры терпят отсутствие полей и неизвестные типы; сбой формы ответа → понятная ошибка и «открыть в браузере»; заглушки обновляются по новой структуре, которую присылает владелец |
| Зеркало исходников отстаёт от облака | проект опирается на несуществующие действия | проверки Ж-N перед каждой фазой — условие начала работ |
| Регресс задач и проектов при обобщении канбана и полей | ломается работающее | существующие тесты — приёмочные и не правятся; обобщение через поставщика поверх старого сервиса; чат не трогаем |
| Модель полей на вариантах теряет типобезопасность | ошибки значений в рантайме | `FieldValue` со строгими конструкторами; кодеки по типу с тестами на снятых данных |
| Рендер чужого HTML (посты, статьи, письма) | загрузка внешних ресурсов, подмена URL файлов | единые ворота `SafeDocument`; внешние ресурсы выключены; файлы только через реестр URL |
| Серверная разметка с действиями (У8) | выполнение не того действия | только свой портал, список разрешённых префиксов, `JsEvent/JsCode` не исполняются |
| Нет pull для диска и, возможно, почты | устаревшие данные | обновление при входе и по кнопке; опрос — только с назначенным владельцем периодом |
| Подписки pull ставит только сервер при «правильной» загрузке | CRM без реального времени | `PullWatches`; при запрете `*mobile` — честная деградация |
| Лента: HTML-ответы и подписанные ключи лайков | раздел неполный | REST `log.blogpost.*`; лайки — по итогам Ж-7 |
| Звонки: закрытый протокол | XL без результата | З0 до любых вложений |
| WebEngine | рост дистрибутива, сборка под Windows | отдельная необязательная библиотека за флагом |
| 20+ разделов в рейле | навигация неудобна, горячие клавиши `Alt+N` кончаются | ленивое создание секций; вид рейла — решение владельца до М1 |
| Долгая инфраструктурная фаза без видимого результата | — | И10 и К1 начинаются рано; первый видимый результат — сетка календаря (К2) |

### 7.0. Принятые решения владельца (2026-11-27)

- Источники: сначала веб-методы портала (ajax/REST); служебные `*mobile`-контроллеры — только там, где веб отдаёт HTML, а не данные.
- Qt WebEngine — необязательная зависимость, только для веб-хоста (последнее средство).
- Правка документов (OnlyOffice/Битрикс Документы) — в браузере.
- Тело письма и сложные статьи — нативный рендер.
- Лента — нативно, включая «нравится» (ключ голоса — из ответа подгрузки ленты).
- Звонки — нативно (своя сигнализация поверх QWebSocket + libwebrtc), после проверки Ж-11.
- Инфраструктура: заморозка `Backend`, пилот «Рабочее время», библиотека `bxcloud`, раскладка `src/<слой>/<домен>/` — да.
- Рейл: порядок и группы с портала, «Ещё», Alt+1…9 — первые девять разделов.
- Тесты — на моках и заглушках; демо-данные на каждый раздел не обязательны.
- Проверки на живом портале — только владелец; ответы портала в репозиторий не сохраняются.
- Порядок фаз — как в разделе 6.
- Блоки, которые портал отдаёт HTML (комментарии события календаря и т. п.), — нативно: разбор ограниченного набора тегов.
- Числа: продление `pull.watch.extend` — раз в 29 минут (как веб); повторы чтения — до 3 попыток с паузами 1, 2, 4 с
  при сетевой ошибке, 5xx и обрыве; изменения — без автоповтора, при ошибке — «Повторить»; `maxResponse` 2 MiB и
  `maxRequests` 12 — без изменений; размер страниц — серверный по умолчанию; предел участников планировщика — с портала.

### 7.2. Решения, которые нужны от владельца (исходный список; см. 7.0)

Без чисел:

1. **Внутренние `*mobile`-контроллеры** (`crmmobile.*`, `mobile.Menu.getMenu`, `intranetmobile.*`,
   `diskmobile.*`): разрешить как источник там, где документированного JSON нет (схема карточки, права,
   подписки pull, меню портала), или держаться только документированных методов ценой функций.
2. **Qt WebEngine** как необязательная зависимость для У9: да или нет. При «нет» крайний случай — всегда
   «открыть в браузере».
3. **Редактирование документов** (OnlyOffice / Bitrix Docs): браузер или У9.
4. **Тело письма и сложные статьи**: нативный рендер с потерями и кнопкой «открыть полностью» или У9.
5. **Лента**, если Ж-7 покажет, что лайки нативно недоступны: только чтение счётчика или У9 для ленты.
6. **Звонки**: после З0 — вариант В (нативно), Б (веб-хост) или остаться на А.
7. **Заморозка `Backend`** и пилотный вынос «Рабочего времени» в домен (И3) — подтвердить.
8. **Отдельная библиотека `bxcloud`** и раскладка `src/<слой>/<домен>/` — подтвердить.
9. **Вид рейла при 20+ разделах**: группы, «Ещё», порядок с портала; судьба `Alt+N`.
10. **Демо-режим**: нужны ли демо-данные для каждого нового раздела или достаточно разделов на
    универсальных модулях (там демо почти бесплатно).
11. **Проверки на живом портале** — решено 2026-11-27: делает только владелец, ответы портала в репозиторий
    не сохраняются, тесты на заглушках.
12. **Порядок фаз**: подтвердить или переставить; когда делать М1 (меню с портала) и В1.
13. **Обходной путь для комментариев события календаря и карточных блоков, которые портал отдаёт HTML**:
    делать через форум/REST позже (К10) или не делать.

Числа — проект их не назначает; где понадобятся, исполнитель остановится и запросит:

| № | Где | Зачем | Что известно |
|---|---|---|---|
| Л1 | Период `pull.watch.extend` в `PullWatches` | продлевать подписки на события | веб-клиент продлевает раз в 29 минут; подписка на сервере живёт ограниченное время |
| Л2 | Задержка слияния pull-событий перед перечитыванием (Календарь, канбан, ленты) | не слать запрос на каждое событие пачки | слишком мало — лишние запросы; слишком много — заметное отставание |
| Л3 | Период опроса там, где pull нет (Диск; Почта и CRM-канбан — по итогам проверок) | свежесть данных | альтернатива без числа: только при входе в раздел и по кнопке |
| Л4 | `maxResponse = 2 MiB` и `maxRequests = 12` в `PortalHttp` для новых разделов | тела писем, большие папки диска, схемы CRM, параллельные запросы при 20 разделах | значения существующие; менять или вводить отдельные для разделов — только по решению |
| Л5 | Размер страницы списков У1, колонок У2, таймлайна У3 | где API требует числа явно | по умолчанию берём серверный размер и не передаём своего; `crm.type.list` отдаёт по 50 |
| Л6 | Диапазон предзагрузки календаря вокруг видимого | плавная навигация по месяцам | `loadEntries` работает с точностью до месяца; без числа грузим только видимое |
| Л7 | Срок жизни кэшей схем полей, раскладок карточек, меню портала | не запрашивать метаданные на каждое открытие | без числа: до перезапуска или смены аккаунта, обновление по кнопке |
| Л8 | Ограничение числа одновременно созданных секций и размера их кэшей в памяти | память при 20+ разделах | без числа: не ограничиваем, секции создаются лениво |
| Л9 | Повторы запросов в новых модулях | устойчивость к сбоям сети | без решения новые модули не повторяют запросы сами; существующие повторы истории чата не меняются |
| Л10 | Предел участников планировщика и размер пачки запросов занятости | форма события | берём `maxPlannerUsers` из ответа портала; своё число не нужно, если владелец согласен |
| Л11 | Параметры звонка (ожидание ответа исходящего, качество видео) | У6 | появятся после З0 |
