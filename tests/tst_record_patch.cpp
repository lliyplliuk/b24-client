#include "core/universal/record_patch.h"
#include "core/universal/static_schema.h"

#include <QTest>

using namespace bx;

namespace {

EntitySchema dealSchema()
{
    StaticSchema schema({QStringLiteral("demo"), QStringLiteral("deal"), {}});
    schema.add(QStringLiteral("title"), QStringLiteral("Название"), FieldType::String).required = FieldRequirement::Always;
    schema.add(QStringLiteral("assignedById"), QStringLiteral("Ответственный"), FieldType::User);
    schema.add(QStringLiteral("observers"), QStringLiteral("Наблюдатели"), FieldType::User).multiple = true;
    schema.add(QStringLiteral("createdTime"), QStringLiteral("Создана"), FieldType::DateTime).readOnly = true;
    schema.add(QStringLiteral("categoryId"), QStringLiteral("Воронка"), FieldType::Category).immutable = true;
    schema.add(QStringLiteral("source"), QStringLiteral("Источник"), FieldType::String).required
        = FieldRequirement::OnCreate;
    schema.setTitleField(QStringLiteral("title"));
    return schema.schema();
}

bool hasError(const QVector<FieldError> &errors, const QString &field, FieldErrorKind kind)
{
    for (const FieldError &error : errors)
        if (error.field == field && error.kind == kind)
            return true;
    return false;
}

} // namespace

class RecordPatchTest final : public QObject {
    Q_OBJECT
private slots:
    void hiddenFieldsAreNeitherViewedNorEdited()
    {
        RecordRights rights;
        rights.update = true;
        rights.hiddenFields = {QStringLiteral("amount")};
        rights.lockedFields = {QStringLiteral("stage")};
        QVERIFY(!rights.canView(QStringLiteral("amount")));
        QVERIFY(!rights.canEdit(QStringLiteral("amount")));
        QVERIFY(rights.canView(QStringLiteral("stage")));
        QVERIFY(!rights.canEdit(QStringLiteral("stage")));
        QVERIFY(rights.canEdit(QStringLiteral("title")));
        rights.read = false;
        QVERIFY(!rights.canView(QStringLiteral("title")));
    }

    void staticSchemaDescribesFields()
    {
        const EntitySchema schema = dealSchema();
        QCOMPARE(schema.entity.domain, QStringLiteral("demo"));
        QCOMPARE(schema.titleField, QStringLiteral("title"));
        QCOMPARE(schema.fields.size(), 6);
        QVERIFY(schema.field(QStringLiteral("observers"))->multiple);
        QVERIFY(!schema.field(QStringLiteral("nope")));
        QVERIFY(schema.field(QStringLiteral("title"))->isRequired(false));
        QVERIFY(schema.field(QStringLiteral("source"))->isRequired(true));
        QVERIFY(!schema.field(QStringLiteral("source"))->isRequired(false));
    }

    void patchCollectsChangesByField()
    {
        RecordPatch patch;
        QVERIFY(!patch.hasChanges());
        patch.set(QStringLiteral("title"), FieldValue::text(QStringLiteral("Новая"), FieldType::String));
        patch.set(QStringLiteral("observers"), FieldValue::empty(FieldType::User, true));
        QVERIFY(patch.hasChanges());
        QVERIFY(patch.contains(QStringLiteral("observers")));
        QVERIFY(patch.value(QStringLiteral("observers")).isEmpty());
        QCOMPARE(patch.changed().size(), 2);
    }

    void patchKeepsErrorsPerField()
    {
        RecordPatch patch;
        patch.addError({QStringLiteral("title"), FieldErrorKind::Rejected, QStringLiteral("Слишком длинно")});
        patch.addError({QString(), FieldErrorKind::Rejected, QStringLiteral("Нет доступа")});
        QVERIFY(patch.hasErrors());
        QCOMPARE(patch.errorsFor(QStringLiteral("title")).size(), 1);
        QCOMPARE(patch.errorsFor(QString()).first().message, QStringLiteral("Нет доступа"));
        QVERIFY(patch.errorsFor(QStringLiteral("observers")).isEmpty());
        patch.clearErrors();
        QVERIFY(!patch.hasErrors());
    }

    void validationOnUpdate()
    {
        const EntitySchema schema = dealSchema();
        RecordRights rights;
        rights.update = true;
        rights.lockedFields.insert(QStringLiteral("assignedById"));

        RecordPatch patch;
        patch.set(QStringLiteral("title"), FieldValue::text(QString(), FieldType::String));
        patch.set(QStringLiteral("createdTime"), FieldValue::dateTime(QDateTime::currentDateTimeUtc()));
        patch.set(QStringLiteral("categoryId"), FieldValue::reference(FieldType::Category, QStringLiteral("5")));
        patch.set(QStringLiteral("observers"), FieldValue::reference(FieldType::User, QStringLiteral("1")));
        patch.set(QStringLiteral("assignedById"), FieldValue::reference(FieldType::User, QStringLiteral("2")));
        patch.set(QStringLiteral("ghost"), FieldValue::integer(1));
        patch.set(QStringLiteral("source"), FieldValue::text(QString(), FieldType::String));

        const QVector<FieldError> errors = patch.validate(schema, rights, false);
        QVERIFY(hasError(errors, QStringLiteral("title"), FieldErrorKind::Required));
        QVERIFY(hasError(errors, QStringLiteral("createdTime"), FieldErrorKind::ReadOnly));
        QVERIFY(hasError(errors, QStringLiteral("categoryId"), FieldErrorKind::Immutable));
        QVERIFY(hasError(errors, QStringLiteral("observers"), FieldErrorKind::MultipleMismatch));
        QVERIFY(hasError(errors, QStringLiteral("assignedById"), FieldErrorKind::Locked));
        QVERIFY(hasError(errors, QStringLiteral("ghost"), FieldErrorKind::UnknownField));
        QVERIFY(!hasError(errors, QStringLiteral("source"), FieldErrorKind::Required));
        QCOMPARE(errors.size(), 6);
    }

    void updateWithoutRightIsRejectedAsWhole()
    {
        RecordPatch patch;
        patch.set(QStringLiteral("title"), FieldValue::text(QStringLiteral("x"), FieldType::String));
        const QVector<FieldError> errors = patch.validate(dealSchema(), RecordRights{}, false);
        QCOMPARE(errors.size(), 1);
        QVERIFY(hasError(errors, QString(), FieldErrorKind::Locked));
    }

    void validationOnCreate()
    {
        const EntitySchema schema = dealSchema();
        RecordPatch patch;
        patch.set(QStringLiteral("categoryId"), FieldValue::reference(FieldType::Category, QStringLiteral("5")));
        const QVector<FieldError> errors = patch.validate(schema, RecordRights{}, true);
        QVERIFY(hasError(errors, QStringLiteral("title"), FieldErrorKind::Required));
        QVERIFY(hasError(errors, QStringLiteral("source"), FieldErrorKind::Required));
        QVERIFY(!hasError(errors, QStringLiteral("categoryId"), FieldErrorKind::Immutable));
        QCOMPARE(errors.size(), 2);
    }

    void diffAndApply()
    {
        const EntitySchema schema = dealSchema();
        Record before;
        before.id = QStringLiteral("1");
        before.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("A"), FieldType::String));
        before.set(*schema.field(QStringLiteral("observers")), FieldValue::users({QStringLiteral("1")}));

        Record after = before;
        after.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("B"), FieldType::String));
        after.set(*schema.field(QStringLiteral("assignedById")),
                  FieldValue::reference(FieldType::User, QStringLiteral("4")));

        const RecordPatch patch = RecordPatch::between(before, after);
        QCOMPARE(patch.changed().size(), 2);
        QCOMPARE(patch.value(QStringLiteral("title")).toText(), QStringLiteral("B"));
        QVERIFY(!patch.contains(QStringLiteral("observers")));

        Record applied = before;
        QVERIFY(patch.applyTo(applied, schema));
        QCOMPARE(applied.value(QStringLiteral("title")).toText(), QStringLiteral("B"));
        QCOMPARE(applied.value(QStringLiteral("assignedById")).toId(), QStringLiteral("4"));
        QCOMPARE(applied.value(QStringLiteral("observers")).ids(), QStringList{QStringLiteral("1")});

        Record removed = after;
        removed.remove(QStringLiteral("assignedById"));
        const RecordPatch clearing = RecordPatch::between(after, removed);
        QVERIFY(clearing.contains(QStringLiteral("assignedById")));
        QVERIFY(clearing.value(QStringLiteral("assignedById")).isEmpty());
        QCOMPARE(clearing.value(QStringLiteral("assignedById")).type(), FieldType::User);
    }

    void expectedOldValuesDetectConflicts()
    {
        const EntitySchema schema = dealSchema();
        Record current;
        current.id = QStringLiteral("1");
        current.set(*schema.field(QStringLiteral("observers")), FieldValue::users({QStringLiteral("1")}));

        RecordPatch patch;
        patch.set(QStringLiteral("observers"), FieldValue::users({QStringLiteral("1"), QStringLiteral("2")}));
        patch.expect(QStringLiteral("observers"), FieldValue::users({QStringLiteral("1")}));
        patch.set(QStringLiteral("title"), FieldValue::text(QStringLiteral("T"), FieldType::String));
        patch.expect(QStringLiteral("title"), FieldValue::empty(FieldType::String));
        QCOMPARE(*patch.expected(QStringLiteral("observers")), FieldValue::users({QStringLiteral("1")}));
        QVERIFY(!patch.expected(QStringLiteral("assignedById")));
        QVERIFY(patch.conflicts(current).isEmpty());

        current.set(*schema.field(QStringLiteral("observers")), FieldValue::users({QStringLiteral("5")}));
        const QVector<FieldError> conflicts = patch.conflicts(current);
        QCOMPARE(conflicts.size(), 1);
        QCOMPARE(conflicts.first().field, QStringLiteral("observers"));
        QCOMPARE(conflicts.first().kind, FieldErrorKind::Conflict);
    }

    void betweenRecordsBaseline()
    {
        const EntitySchema schema = dealSchema();
        Record before;
        before.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("A"), FieldType::String));
        Record after = before;
        after.set(*schema.field(QStringLiteral("title")), FieldValue::text(QStringLiteral("B"), FieldType::String));
        const RecordPatch patch = RecordPatch::between(before, after);
        QCOMPARE(patch.expected(QStringLiteral("title"))->toText(), QStringLiteral("A"));
    }

    void notesTravelWithTheChange()
    {
        RecordPatch patch;
        patch.set(QStringLiteral("deadline"), FieldValue::dateTime(QDateTime::currentDateTimeUtc()));
        patch.setNote(QStringLiteral("deadline"), QStringLiteral("Клиент попросил перенести"));
        QCOMPARE(patch.note(QStringLiteral("deadline")), QStringLiteral("Клиент попросил перенести"));
        QVERIFY(patch.note(QStringLiteral("title")).isEmpty());
        QCOMPARE(patch.notes().size(), 1);
        patch.unset(QStringLiteral("deadline"));
        QVERIFY(patch.note(QStringLiteral("deadline")).isEmpty());
    }

    void stageDependentRequirement()
    {
        StaticSchema builder({QStringLiteral("crm"), QStringLiteral("2"), {}});
        builder.add(QStringLiteral("stageId"), QStringLiteral("Стадия"), FieldType::Status);
        builder.add(QStringLiteral("closeReason"), QStringLiteral("Причина"), FieldType::String);
        // crm "required from stage": the field is required once the deal is at WON or LOSE.
        builder.addRequirementRule({QStringLiteral("closeReason"), QStringLiteral("stageId"),
                                    {QStringLiteral("C1:WON"), QStringLiteral("C1:LOSE")}});
        const EntitySchema schema = builder.schema();
        RecordRights rights;
        rights.update = true;

        Record current;
        current.set(*schema.field(QStringLiteral("stageId")), FieldValue::reference(FieldType::Status, QStringLiteral("C1:NEW")));

        RecordPatch toWon;
        toWon.set(QStringLiteral("stageId"), FieldValue::reference(FieldType::Status, QStringLiteral("C1:WON")));
        QVERIFY(hasError(toWon.validate(schema, rights, false, current), QStringLiteral("closeReason"),
                         FieldErrorKind::Required));
        toWon.set(QStringLiteral("closeReason"), FieldValue::text(QStringLiteral("Купили"), FieldType::String));
        QVERIFY(toWon.validate(schema, rights, false, current).isEmpty());

        RecordPatch toWork;
        toWork.set(QStringLiteral("stageId"), FieldValue::reference(FieldType::Status, QStringLiteral("C1:WORK")));
        QVERIFY(toWork.validate(schema, rights, false, current).isEmpty());

        Record won = current;
        won.set(*schema.field(QStringLiteral("stageId")), FieldValue::reference(FieldType::Status, QStringLiteral("C1:WON")));
        won.set(*schema.field(QStringLiteral("closeReason")), FieldValue::text(QStringLiteral("x"), FieldType::String));
        RecordPatch clearing;
        clearing.set(QStringLiteral("closeReason"), FieldValue::empty(FieldType::String));
        QVERIFY(hasError(clearing.validate(schema, rights, false, won), QStringLiteral("closeReason"),
                         FieldErrorKind::Required));
        RecordPatch untouched;
        untouched.set(QStringLiteral("stageId"), FieldValue::reference(FieldType::Status, QStringLiteral("C1:LOSE")));
        QVERIFY(untouched.validate(schema, rights, false, won).isEmpty());
    }
};

QTEST_GUILESS_MAIN(RecordPatchTest)
#include "tst_record_patch.moc"
