#include "core/universal/memory_record_source.h"
#include "core/universal/static_schema.h"

#include <QSignalSpy>
#include <QTest>

using namespace bx;

namespace {

EntitySchema contactSchema()
{
    StaticSchema schema({QStringLiteral("demo"), QStringLiteral("contact"), {}});
    schema.add(QStringLiteral("name"), QStringLiteral("Имя"), FieldType::String).required = FieldRequirement::Always;
    FieldDescriptor &age = schema.add(QStringLiteral("age"), QStringLiteral("Возраст"), FieldType::Integer);
    age.sortable = true;
    age.filterable = true;
    schema.add(QStringLiteral("ownerId"), QStringLiteral("Ответственный"), FieldType::User).filterable = true;
    schema.add(QStringLiteral("size"), QStringLiteral("Габариты"), FieldType::Composite).sortable = true;
    schema.setTitleField(QStringLiteral("name"));
    return schema.schema();
}

Record contact(const EntitySchema &schema, const QString &id, const QString &name, qint64 age, const QString &owner)
{
    Record record;
    record.id = id;
    record.rights.update = true;
    record.rights.remove = true;
    record.set(*schema.field(QStringLiteral("name")), FieldValue::text(name, FieldType::String));
    record.set(*schema.field(QStringLiteral("age")), FieldValue::integer(age));
    record.set(*schema.field(QStringLiteral("ownerId")), FieldValue::reference(FieldType::User, owner));
    return record;
}

QStringList ids(const QVector<Record> &rows)
{
    QStringList out;
    for (const Record &row : rows)
        out << row.id;
    return out;
}

quint64 requestOf(const QList<QVariant> &signal) { return signal.at(0).value<quint64>(); }

struct Fixture {
    EntitySchema schema = contactSchema();
    MemoryRecordSource source{schema, 2};
    Fixture()
    {
        source.seed({contact(schema, QStringLiteral("1"), QStringLiteral("Анна"), 30, QStringLiteral("10")),
                     contact(schema, QStringLiteral("2"), QStringLiteral("Борис"), 25, QStringLiteral("11")),
                     contact(schema, QStringLiteral("3"), QStringLiteral("Вера"), 41, QStringLiteral("10")),
                     contact(schema, QStringLiteral("4"), QStringLiteral("Анатолий"), 19, QStringLiteral("10"))});
    }
    // Answers come in request order: waiting for a later sentinel proves nothing else is pending.
    void drain()
    {
        QSignalSpy schema(&source, &RecordSource::schemaLoaded);
        const quint64 sentinel = source.requestSchema();
        QVERIFY(schema.wait());
        QCOMPARE(requestOf(schema.first()), sentinel);
    }
};

} // namespace

class MemoryRecordSourceTest final : public QObject {
    Q_OBJECT
private slots:
    void schemaArrivesAsynchronouslyWithItsRequest()
    {
        Fixture f;
        QSignalSpy loaded(&f.source, &RecordSource::schemaLoaded);
        const quint64 request = f.source.requestSchema();
        QVERIFY(request != 0);
        QCOMPARE(loaded.size(), 0);
        QVERIFY(loaded.wait());
        QCOMPARE(requestOf(loaded.first()), request);
        QCOMPARE(loaded.first().at(1).value<EntitySchema>().titleField, QStringLiteral("name"));
    }

    void pagesFollowTheCursorAndEchoIt()
    {
        Fixture f;
        QSignalSpy pages(&f.source, &RecordSource::pageLoaded);
        const quint64 first = f.source.requestPage(RecordQuery{}, QString());
        QVERIFY(pages.wait());
        QCOMPARE(requestOf(pages.at(0)), first);
        QVERIFY(pages.at(0).at(2).toString().isEmpty());
        QCOMPARE(ids(pages.at(0).at(3).value<QVector<Record>>()), (QStringList{"1", "2"}));
        const QString next = pages.at(0).at(4).toString();
        QVERIFY(!next.isEmpty());

        const quint64 second = f.source.requestPage(RecordQuery{}, next);
        QVERIFY(second != first);
        QVERIFY(pages.wait());
        QCOMPARE(requestOf(pages.at(1)), second);
        QCOMPARE(pages.at(1).at(2).toString(), next);
        QCOMPARE(ids(pages.at(1).at(3).value<QVector<Record>>()), (QStringList{"3", "4"}));
        QVERIFY(pages.at(1).at(4).toString().isEmpty());
    }

    void refreshDuringSecondPageLoad()
    {
        Fixture f;
        QSignalSpy pages(&f.source, &RecordSource::pageLoaded);
        f.source.requestPage(RecordQuery{}, QString());
        QVERIFY(pages.wait());
        const QString next = pages.takeFirst().at(4).toString();

        const quint64 secondPage = f.source.requestPage(RecordQuery{}, next);
        // F5 while page 2 is in flight: the list drops page 2 and starts over.
        f.source.cancel(secondPage);
        const quint64 refresh = f.source.requestPage(RecordQuery{}, QString());
        f.drain();
        QCOMPARE(pages.size(), 1);
        QCOMPARE(requestOf(pages.first()), refresh);
        QCOMPARE(ids(pages.first().at(3).value<QVector<Record>>()), (QStringList{"1", "2"}));
    }

    void queryAThenBThenA()
    {
        Fixture f;
        QSignalSpy pages(&f.source, &RecordSource::pageLoaded);
        RecordQuery a;
        a.search = QStringLiteral("ан");
        RecordQuery b;
        b.search = QStringLiteral("вера");
        const quint64 a1 = f.source.requestPage(a, QString());
        const quint64 b1 = f.source.requestPage(b, QString());
        const quint64 a2 = f.source.requestPage(a, QString());
        f.drain();
        QCOMPARE(pages.size(), 3);
        // Same query twice: only the request id tells the current answer from the stale one.
        QCOMPARE(requestOf(pages.at(0)), a1);
        QCOMPARE(requestOf(pages.at(1)), b1);
        QCOMPARE(requestOf(pages.at(2)), a2);
        QCOMPARE(pages.at(2).at(1).value<RecordQuery>(), a);
        QCOMPARE(ids(pages.at(1).at(3).value<QVector<Record>>()), QStringList{"3"});
        QVERIFY(a1 != a2);
    }

    void unknownCursorFailsWithStructuredError()
    {
        Fixture f;
        QSignalSpy failed(&f.source, &RecordSource::failed);
        const quint64 request = f.source.requestPage(RecordQuery{}, QStringLiteral("garbage"));
        QVERIFY(failed.wait());
        const auto error = failed.first().first().value<RecordSourceError>();
        QCOMPARE(error.request, request);
        QCOMPARE(error.kind, RecordSourceErrorKind::InvalidCursor);
    }

    void searchFilterAndSort()
    {
        Fixture f;
        QSignalSpy pages(&f.source, &RecordSource::pageLoaded);
        RecordQuery query;
        query.search = QStringLiteral("ан");
        query.filters.append({QStringLiteral("ownerId"), FieldValue::reference(FieldType::User, QStringLiteral("10"))});
        query.sortField = QStringLiteral("age");
        f.source.requestPage(query, QString());
        QVERIFY(pages.wait());
        QCOMPARE(pages.first().at(1).value<RecordQuery>(), query);
        QCOMPARE(ids(pages.first().at(3).value<QVector<Record>>()), (QStringList{"4", "1"}));

        query.descending = true;
        query.search.clear();
        f.source.requestPage(query, QString());
        QVERIFY(pages.wait());
        QCOMPARE(ids(pages.at(1).at(3).value<QVector<Record>>()), (QStringList{"3", "1"}));
    }

    void searchFindsPeopleOfATitleFieldByName()
    {
        // An employee list: the title field holds the person, not a text.
        StaticSchema people({QStringLiteral("demo"), QStringLiteral("people"), {}});
        people.add(QStringLiteral("person"), QStringLiteral("Сотрудник"), FieldType::User);
        people.add(QStringLiteral("owner"), QStringLiteral("Руководитель"), FieldType::User);
        people.setTitleField(QStringLiteral("person"));
        const EntitySchema schema = people.schema();
        const auto person = [&schema](const QString &id, const QString &name, const QString &owner) {
            Record record;
            record.id = id;
            record.set(*schema.field(QStringLiteral("person")),
                       FieldValue::reference(FieldType::User, FieldReference{id, name}));
            record.set(*schema.field(QStringLiteral("owner")),
                       FieldValue::reference(FieldType::User, FieldReference{QStringLiteral("9"), owner}));
            return record;
        };
        MemoryRecordSource source(schema, 0);
        source.seed({person(QStringLiteral("1"), QStringLiteral("Анна Петрова"), QStringLiteral("Сидоров")),
                     person(QStringLiteral("2"), QStringLiteral("Иван Сидоров"), QStringLiteral("Петрова"))});
        QSignalSpy pages(&source, &RecordSource::pageLoaded);
        RecordQuery query;
        query.search = QStringLiteral("петрова");
        source.requestPage(query, QString());
        QVERIFY(pages.wait());
        // Only the title field is searched by reference titles: the owner's name does not match.
        QCOMPARE(ids(pages.first().at(3).value<QVector<Record>>()), QStringList{QStringLiteral("1")});
    }

    void sortByUnorderableOrUnsortableFieldIsRefused()
    {
        Fixture f;
        QSignalSpy failed(&f.source, &RecordSource::failed);
        QSignalSpy pages(&f.source, &RecordSource::pageLoaded);
        RecordQuery composite;
        composite.sortField = QStringLiteral("size"); // declared sortable, but a composite has no order
        f.source.requestPage(composite, QString());
        RecordQuery unsortable;
        unsortable.sortField = QStringLiteral("name"); // not sortable in the schema
        f.source.requestPage(unsortable, QString());
        f.drain();
        QCOMPARE(pages.size(), 0);
        QCOMPARE(failed.size(), 2);
        QCOMPARE(failed.at(0).first().value<RecordSourceError>().kind, RecordSourceErrorKind::InvalidQuery);
        QCOMPARE(failed.at(1).first().value<RecordSourceError>().kind, RecordSourceErrorKind::InvalidQuery);
    }

    void recordById()
    {
        Fixture f;
        QSignalSpy loaded(&f.source, &RecordSource::recordLoaded);
        QSignalSpy failed(&f.source, &RecordSource::failed);
        const quint64 request = f.source.requestRecord(QStringLiteral("2"));
        QVERIFY(loaded.wait());
        QCOMPARE(requestOf(loaded.first()), request);
        QCOMPARE(loaded.first().at(1).value<Record>().value(QStringLiteral("name")).toText(), QStringLiteral("Борис"));
        const quint64 missing = f.source.requestRecord(QStringLiteral("99"));
        QVERIFY(failed.wait());
        const auto error = failed.first().first().value<RecordSourceError>();
        QCOMPARE(error.request, missing);
        QCOMPARE(error.recordId, QStringLiteral("99"));
        QCOMPARE(error.kind, RecordSourceErrorKind::NotFound);
        QCOMPARE(loaded.size(), 1);
    }

    void savePatchUpdatesAndSignals()
    {
        Fixture f;
        QSignalSpy saved(&f.source, &RecordSource::recordSaved);
        QSignalSpy changed(&f.source, &RecordSource::recordChanged);
        RecordPatch patch;
        patch.set(QStringLiteral("age"), FieldValue::integer(31));
        const quint64 request = f.source.save(QStringLiteral("1"), patch);
        QCOMPARE(saved.size(), 0);
        QVERIFY(saved.wait());
        QCOMPARE(requestOf(saved.first()), request);
        QCOMPARE(saved.first().at(1).toString(), QStringLiteral("1"));
        QCOMPARE(saved.first().at(2).value<Record>().value(QStringLiteral("age")).toInteger(), 31);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(f.source.record(QStringLiteral("1"))->value(QStringLiteral("age")).toInteger(), 31);
    }

    void twoConcurrentCreatesAreTold()
    {
        Fixture f;
        QSignalSpy saved(&f.source, &RecordSource::recordSaved);
        RecordPatch gleb;
        gleb.set(QStringLiteral("name"), FieldValue::text(QStringLiteral("Глеб"), FieldType::String));
        RecordPatch dina;
        dina.set(QStringLiteral("name"), FieldValue::text(QStringLiteral("Дина"), FieldType::String));
        const quint64 first = f.source.save(QString(), gleb);
        const quint64 second = f.source.save(QString(), dina);
        f.drain();
        QCOMPARE(saved.size(), 2);
        QHash<quint64, Record> byRequest;
        for (const auto &signal : saved) {
            QVERIFY(signal.at(1).toString().isEmpty());
            byRequest.insert(requestOf(signal), signal.at(2).value<Record>());
        }
        QCOMPARE(byRequest.value(first).value(QStringLiteral("name")).toText(), QStringLiteral("Глеб"));
        QCOMPARE(byRequest.value(second).value(QStringLiteral("name")).toText(), QStringLiteral("Дина"));
        QVERIFY(byRequest.value(first).id != byRequest.value(second).id);
        QVERIFY(f.source.record(byRequest.value(first).id));
        QVERIFY(f.source.record(byRequest.value(second).id));
    }

    void resetDropsLateResults()
    {
        Fixture f;
        QSignalSpy pages(&f.source, &RecordSource::pageLoaded);
        QSignalSpy saved(&f.source, &RecordSource::recordSaved);
        QSignalSpy failed(&f.source, &RecordSource::failed);
        f.source.requestPage(RecordQuery{}, QString());
        RecordPatch patch;
        patch.set(QStringLiteral("age"), FieldValue::integer(1));
        f.source.save(QStringLiteral("1"), patch);
        f.source.requestRecord(QStringLiteral("99"));
        f.source.reset(); // account switch
        f.drain();
        QCOMPARE(pages.size(), 0);
        QCOMPARE(saved.size(), 0);
        QCOMPARE(failed.size(), 0);

        const quint64 after = f.source.requestPage(RecordQuery{}, QString());
        QVERIFY(pages.wait());
        QCOMPARE(requestOf(pages.first()), after);
    }

    void invalidPatchIsRejectedWithFieldErrors()
    {
        Fixture f;
        QSignalSpy rejected(&f.source, &RecordSource::saveRejected);
        QSignalSpy saved(&f.source, &RecordSource::recordSaved);
        RecordPatch patch;
        patch.set(QStringLiteral("name"), FieldValue::text(QString(), FieldType::String));
        const quint64 request = f.source.save(QStringLiteral("1"), patch);
        QVERIFY(rejected.wait());
        QCOMPARE(requestOf(rejected.first()), request);
        const auto errors = rejected.first().at(2).value<QVector<FieldError>>();
        QCOMPARE(errors.size(), 1);
        QCOMPARE(errors.first().field, QStringLiteral("name"));
        QCOMPARE(errors.first().kind, FieldErrorKind::Required);
        QCOMPARE(saved.size(), 0);
        QCOMPARE(f.source.record(QStringLiteral("1"))->value(QStringLiteral("name")).toText(), QStringLiteral("Анна"));
    }

    void serverStyleRejectionCanBeStaged()
    {
        Fixture f;
        QSignalSpy rejected(&f.source, &RecordSource::saveRejected);
        f.source.rejectNextSave({{QStringLiteral("age"), FieldErrorKind::Rejected, QStringLiteral("Недопустимо")}});
        RecordPatch patch;
        patch.set(QStringLiteral("age"), FieldValue::integer(5));
        f.source.save(QStringLiteral("1"), patch);
        QVERIFY(rejected.wait());
        QCOMPARE(rejected.first().at(2).value<QVector<FieldError>>().first().message, QStringLiteral("Недопустимо"));
        QCOMPARE(f.source.record(QStringLiteral("1"))->value(QStringLiteral("age")).toInteger(), 30);
    }

    void staleExpectedValueIsRejectedAsConflict()
    {
        Fixture f;
        QSignalSpy rejected(&f.source, &RecordSource::saveRejected);
        RecordPatch patch;
        patch.set(QStringLiteral("age"), FieldValue::integer(31));
        patch.expect(QStringLiteral("age"), FieldValue::integer(29));
        f.source.save(QStringLiteral("1"), patch);
        QVERIFY(rejected.wait());
        const auto errors = rejected.first().at(2).value<QVector<FieldError>>();
        QCOMPARE(errors.size(), 1);
        QCOMPARE(errors.first().kind, FieldErrorKind::Conflict);
        QCOMPARE(f.source.record(QStringLiteral("1"))->value(QStringLiteral("age")).toInteger(), 30);
    }

    void removeAndExternalChange()
    {
        Fixture f;
        QSignalSpy removed(&f.source, &RecordSource::recordRemoved);
        QSignalSpy changed(&f.source, &RecordSource::recordChanged);
        const quint64 request = f.source.remove(QStringLiteral("2"));
        QVERIFY(removed.wait());
        QCOMPARE(requestOf(removed.first()), request);
        QCOMPARE(removed.first().at(1).toString(), QStringLiteral("2"));
        QVERIFY(!f.source.record(QStringLiteral("2")));

        Record outside = *f.source.record(QStringLiteral("3"));
        outside.set(*f.schema.field(QStringLiteral("age")), FieldValue::integer(42));
        f.source.put(outside);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toString(), QStringLiteral("3"));
    }

    void removeWithoutRightFails()
    {
        Fixture f;
        Record locked = *f.source.record(QStringLiteral("1"));
        locked.rights.remove = false;
        f.source.seed({locked});
        QSignalSpy failed(&f.source, &RecordSource::failed);
        QSignalSpy removed(&f.source, &RecordSource::recordRemoved);
        f.source.remove(QStringLiteral("1"));
        QVERIFY(failed.wait());
        const auto error = failed.first().first().value<RecordSourceError>();
        QCOMPARE(error.kind, RecordSourceErrorKind::Forbidden);
        QCOMPARE(error.recordId, QStringLiteral("1"));
        QCOMPARE(removed.size(), 0);
        QVERIFY(f.source.record(QStringLiteral("1")));
    }
};

QTEST_GUILESS_MAIN(MemoryRecordSourceTest)
#include "tst_memory_record_source.moc"
