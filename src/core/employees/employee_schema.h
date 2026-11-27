#pragma once

#include "core/universal/entity_schema.h"

#include <QString>

namespace bx {

// Field codes of the employee list (dialect 0, a schema described here). Every source of the domain
// (cloud, demo, test doubles) fills records by these codes.
namespace employee_field {
inline const QString name = QStringLiteral("name");             // User: id, full name, photo
inline const QString position = QStringLiteral("position");     // String: WORK_POSITION
inline const QString department = QStringLiteral("department"); // Department, multiple: UF_DEPARTMENT
inline const QString email = QStringLiteral("email");           // Multifield "email"
inline const QString phone = QStringLiteral("phone");           // Multifield "phone": work, mobile, inner
inline const QString online = QStringLiteral("online");         // Boolean: in the network now
inline const QString lastActivity = QStringLiteral("lastActivity"); // DateTime: last seen
inline const QString absent = QStringLiteral("absent");         // Boolean: vacation, sick leave… today
inline const QString absentUntil = QStringLiteral("absentUntil"); // Date: last day of the absence
inline const QString mobileApp = QStringLiteral("mobileApp");   // Boolean: uses the mobile application
inline const QString desktopApp = QStringLiteral("desktopApp"); // Boolean: uses the desktop application
} // namespace employee_field

// What a source knows besides the always-present columns. Two-factor authentication is not here:
// no web method gives it (only intranetmobile.Employees.*, architecture 7.0 — web methods first), so
// the column does not exist until the owner decides on a source (Ж-4).
struct EmployeeSchemaOptions {
    bool appUsage = false; // mobileApp and desktopApp columns
};

// The employee list: name (title field, with the photo), position, department, e-mail, phones,
// presence, absence and, when the source has them, the application columns. Department options are
// the company departments; a source fills them once it knows them (setEmployeeDepartments).
EntitySchema employeeSchema(const EmployeeSchemaOptions &options = {});
// Replaces the options of the department field (the department filter and the cell titles).
void setEmployeeDepartments(EntitySchema &schema, const QVector<FieldOption> &departments);

} // namespace bx
