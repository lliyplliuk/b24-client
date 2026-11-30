#pragma once

// A local HTTPS portal for tests: a TLS front (QSslServer with a test-only certificate for localhost)
// that pipes every connection to a plain local HTTP server, e.g. CloudFixture. trustTestCertificate()
// adds the certificate to the process's default TLS configuration, so the client's own requests to
// https://127.0.0.1:<port> verify it exactly as they verify a real portal. Nothing leaves the machine.

#include <QHostAddress>
#include <QPointer>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslServer>
#include <QSslSocket>
#include <QTcpSocket>
#include <QUrl>

namespace tls_test {

// Test-only self-signed certificate for CN=localhost (SAN localhost, 127.0.0.1), valid until 2126.
// Generated for the tests with: openssl req -x509 -newkey rsa:2048 -nodes -days 36500 -subj /CN=localhost
// -addext subjectAltName=DNS:localhost,IP:127.0.0.1. It protects nothing; the private key is public on purpose.
inline constexpr char kTestCertificate[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIIDJzCCAg+gAwIBAgIURRhsQMKupoK3A6PTE3/o4EKJb/EwDQYJKoZIhvcNAQEL
BQAwFDESMBAGA1UEAwwJbG9jYWxob3N0MCAXDTI2MTEzMDE4MjA1NVoYDzIxMjYx
MTA2MTgyMDU1WjAUMRIwEAYDVQQDDAlsb2NhbGhvc3QwggEiMA0GCSqGSIb3DQEB
AQUAA4IBDwAwggEKAoIBAQCxiAxH/adqgNDEFpRmScxMGixh0R8H3JXP+QAcP2GZ
f0QXmUbxudgRppj/n+7T9NJNa8MufMEP2Zpi6U6+E6+zZumJWcvHSPDxzOo6TSUV
lmBQgin9QjVUbsME6YWcqAa7NTaGkq+NkT4DlGeuGCw7gzTMQFZhKZZkCcwSVWCF
YQ7mTFcOzmuGMKUEBD6sgekbFJ6KyEU0qZFfUsfZz+unIhp8M7SviGG8D7vkXZl/
uh1ufrmtQGCMiKFJTbvB0MKWMgZOm2mMZ9i5u8DOO926jlkCbis5qFO0IY430Tde
O3UuNsbZtb95n01+6D2K/I293JasH/h/YAQKWg95HQ1dAgMBAAGjbzBtMB0GA1Ud
DgQWBBSIeL5r+Y0jjZledgxI+9Pz5x2IljAfBgNVHSMEGDAWgBSIeL5r+Y0jjZle
dgxI+9Pz5x2IljAPBgNVHRMBAf8EBTADAQH/MBoGA1UdEQQTMBGCCWxvY2FsaG9z
dIcEfwAAATANBgkqhkiG9w0BAQsFAAOCAQEAcH+Hbr3Zc/gPLADurBbvZZ9okvdN
8DL09cTVtcCWsgbtm6wRFvIOOY9naiv1xlyISpcuYYubPrfjIdL+qV7wFKfT2qHb
srSZO2XADJwJymWoLs9SUtjWa1b8H/UY7nLhaI3kfdNNiNqXExss62FHd1Da8clq
jPD+GzYhJzPLwYm+A4kp7DFTiAoc7++rELrqC298izmxYrrgevSdpoDr9NXamkFl
Pq1YVsfjC0zhBqJwBBtFHwmw8C3eIpBiIZ352jzzQTvHucuH6KW0VT98GIBOGnK8
RrNW2JDTlX4lkmzkbZR1t8so6MKn6Vg5r8P28EJBDdrfTEPBgZ5ot9KOJw==
-----END CERTIFICATE-----
)PEM";
inline constexpr char kTestPrivateKey[] = R"PEM(
-----BEGIN PRIVATE KEY-----
MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQCxiAxH/adqgNDE
FpRmScxMGixh0R8H3JXP+QAcP2GZf0QXmUbxudgRppj/n+7T9NJNa8MufMEP2Zpi
6U6+E6+zZumJWcvHSPDxzOo6TSUVlmBQgin9QjVUbsME6YWcqAa7NTaGkq+NkT4D
lGeuGCw7gzTMQFZhKZZkCcwSVWCFYQ7mTFcOzmuGMKUEBD6sgekbFJ6KyEU0qZFf
UsfZz+unIhp8M7SviGG8D7vkXZl/uh1ufrmtQGCMiKFJTbvB0MKWMgZOm2mMZ9i5
u8DOO926jlkCbis5qFO0IY430TdeO3UuNsbZtb95n01+6D2K/I293JasH/h/YAQK
Wg95HQ1dAgMBAAECggEARXyWLgFi62VTEUUzPZwqCil+cKTtC+Mzgi0YdXX7ahyt
lr0ITynqH/KA1SEQ1kZvoB0LTuFGocEO1CM0jmJfNY2U4A1VHQH4SPRnQ32Zg8sR
lMF11Op6vDsEOyJ6CRidVd4couy8KOGOD9GhCTvt6DdRTZbrGGmyMyLAjPZ86oct
bjDFe4TCqq+tvOdb+VvpCb+D9dQwF6+1Ao/KDpsbRWv2HPxPQed5964Zy8tgW+iR
wKALDIrtnUtGu85YSNRv0HR2qP33AFqk1zBJWa6RN5+RVfjtKfX2+Wp3cjCHIcQj
mikom+tn8fr/N2ioQwOyWJ/11W/sEstQxai2MLPJIwKBgQDV3v7vnC6fIfpfGyNs
Gb0c4msU8v1wJUslSRlgAg0JQD7E4aDnMNc1ZeZEyib0F0oBDkH4iqu5FTT5JXpO
2ph+/oMbCW3Cx9LDYf+VIWhaXT3IVTEJvFWLvb5Qje7tWj+rqhqBSC9cDpeCtcN5
KLRjCPBWaoVl8uyDBumgYoqy9wKBgQDUgIgN64Izesc1EBA7v+JW3u6mvu/kvBkt
9s8301GNuNNryinZ9nGfUE7dgKAuqftW0keqbg3YAuCMT2MwtmknfDIfuaNGXl8c
KSHs7n/7cOhOJ7b7/HJDb2y890iTPD4eu0v7qpWaperkrz86KQcKC1Ir35A/hLzh
dGWpgGOZSwKBgAGJe72PGsqr/NeoI0YInVJS0kAxSt7+dZ7L+rG08hEJ9CmIEZb3
w+QvWktORJ9md3KwforhvEA1Rc8wlMNyULxA6gJMvAw1UW90Cdkxh0V2/BWvfw25
28eIUpDTpE7yYhjCvTQGp8h6ll4rHj+Fql431zpXw6Oq7kY2y4EKlEKbAoGBAIk0
kCREuqWYkcT+IS0jAPZMLNU3FVef57YY1MTbyZ1zB/dh6dHU4JoX1UQJh+N5V1JA
pYsyUff2K5wMqiPKs2yOMSLwzq5hwpFBMal0eOgVh7jmxaw/3FsUN6ZvF8oRLJ7V
GgNdqgjXNin/yRg5Y1Ul6CFx0QZiIz6C1B00S5qvAoGAOHgc/W7W+hGeWtN7Ebj+
onxucAxNMFqJmjKyggTLQ6Vf/1j6mulhv7WYMbyAjUdaFZ8fShZ/+PrrrHyrMQq3
N87sYdD8CHx2MrWRZ/MgmTjIRsM1bqnAt24kq0F8sZVq7xvbtsf6veONO+o1cEiL
yZNu7ayWTMqVT3IZabUxglo=
-----END PRIVATE KEY-----
)PEM";

inline QSslCertificate testCertificate()
{
    return QSslCertificate(QByteArray(kTestCertificate), QSsl::Pem);
}

inline void trustTestCertificate()
{
    auto configuration = QSslConfiguration::defaultConfiguration();
    configuration.addCaCertificate(testCertificate());
    QSslConfiguration::setDefaultConfiguration(configuration);
}

class TlsPortal final : public QObject {
public:
    // Pipes to the plain HTTP server on 127.0.0.1:target.
    bool start(quint16 target)
    {
        m_target = target;
        QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
        configuration.setLocalCertificate(testCertificate());
        configuration.setPrivateKey(QSslKey(QByteArray(kTestPrivateKey), QSsl::Rsa, QSsl::Pem));
        configuration.setPeerVerifyMode(QSslSocket::VerifyNone);
        m_server.setSslConfiguration(configuration);
        QObject::connect(&m_server, &QTcpServer::pendingConnectionAvailable, this, [this] {
            while (auto *client = m_server.nextPendingConnection())
                pipe(client);
        });
        return m_server.listen(QHostAddress::LocalHost);
    }
    QUrl origin() const { return QUrl(QStringLiteral("https://127.0.0.1:%1").arg(m_server.serverPort())); }
    int connections() const { return m_connections; }

private:
    void pipe(QTcpSocket *client)
    {
        ++m_connections;
        client->setParent(this);
        auto *upstream = new QTcpSocket(client);
        QPointer<QTcpSocket> front(client);
        QObject::connect(client, &QTcpSocket::readyRead, upstream, [client, upstream] {
            upstream->write(client->readAll());
        });
        QObject::connect(upstream, &QTcpSocket::readyRead, client, [client, upstream] {
            client->write(upstream->readAll());
        });
        QObject::connect(upstream, &QTcpSocket::disconnected, client, [client, upstream] {
            client->write(upstream->readAll());
            client->disconnectFromHost();
        });
        QObject::connect(client, &QTcpSocket::disconnected, client, [client] { client->deleteLater(); });
        QObject::connect(upstream, &QTcpSocket::connected, upstream, [client, upstream] {
            if (client->bytesAvailable() > 0)
                upstream->write(client->readAll());
        });
        upstream->connectToHost(QHostAddress::LocalHost, m_target);
    }

    QSslServer m_server;
    quint16 m_target = 0;
    int m_connections = 0;
};

} // namespace tls_test
