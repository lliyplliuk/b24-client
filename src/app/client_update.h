#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <functional>
#include <optional>

class QNetworkReply;

namespace bx::update {

// One published package of the client: the release asset it is downloaded from and its wording.
struct UpdatePackage {
    QString platform;      // shown to the user: "Windows", "Linux"
    QString assetSuffix;   // release asset is bitrix24-client-<tag>-<assetSuffix>
    QString downloadLabel; // button and notification action
};

const UpdatePackage &windowsPackage();
const UpdatePackage &linuxPackage();

struct ClientRelease {
    QString tag;
    QUrl downloadUrl;
};

// The version marker the release publication writes next to the packaged executable.
QString readPackageVersion(const QString &filePath);
std::optional<ClientRelease> newerRelease(const UpdatePackage &package, const QString &installedVersion,
                                          const QByteArray &response);

class ClientUpdateChecker final : public QObject {
public:
    using Notice = std::function<void(const ClientRelease &)>;
    using Response = std::function<void(const QByteArray &)>;
    using Fetch = std::function<void(Response)>;

    ClientUpdateChecker(UpdatePackage package, QString installedVersion, Notice startup, Notice periodic,
                        Fetch fetch = {});
    void start();

private:
    void check(const Notice &notify);
    void fetchLatest(Response complete);

    UpdatePackage m_package;
    QString m_minimumVersion;
    Notice m_startup;
    Notice m_periodic;
    Fetch m_fetch;
    QNetworkAccessManager m_network;
    QTimer m_period;
    QPointer<QNetworkReply> m_pending;
};

} // namespace bx::update
