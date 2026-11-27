#pragma once

#include <QStringList>

namespace bx {

// A field becomes required while another field holds one of the listed ids. CRM "required from
// stage": {field:"closeReason", whenField:"stageId", whenValues:{"C1:WON","C1:LOSE"}}.
struct FieldRequirementRule {
    QString field;
    QString whenField;
    QStringList whenValues;
};

} // namespace bx
