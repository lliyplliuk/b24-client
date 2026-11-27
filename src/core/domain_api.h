#pragma once

#include <QLatin1String>
#include <QObject>
#include <QString>

namespace bx {

// The narrow contract of one portal section ("worktime", "calendar"…). A section receives its
// own domain interface and never sees the rest of Backend. Implementations: cloud, demo, test doubles.
class DomainApi : public QObject {
    Q_OBJECT
public:
    explicit DomainApi(QObject *parent = nullptr);
    ~DomainApi() override;

    virtual QLatin1String domainId() const = 0;

signals:
    // Reaches Backend::failed through the registry, so failures keep one path to the UI.
    void failed(const QString &operation, const QString &detail);
};

} // namespace bx
