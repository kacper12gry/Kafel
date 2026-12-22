#include "ipp.h"

#include <QFile>
#include <QtEndian>

#include <cstring>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace Ipp {

template<typename T> static QByteArray big(T v) { char b[sizeof(T)]; qToBigEndian(v, b); return QByteArray(b, sizeof b); }

Request::Request(quint16 op)
{
    m_data = big<quint16>(0x0200) + big<quint16>(op) + big<quint32>(1) + char(Operation);
    add(Charset, "attributes-charset", QStringLiteral("utf-8"));        // te dwa muszą być pierwsze
    add(Language, "attributes-natural-language", QStringLiteral("pl"));
}

void Request::attribute(Tag tag, const QByteArray &name, const QByteArray &value)
{
    m_data += char(tag) + big<quint16>(quint16(name.size())) + name + big<quint16>(quint16(value.size())) + value;
}

Request &Request::add(Tag tag, const char *name, const QString &value)
{
    attribute(tag, name, value.toUtf8().left(1023));
    return *this;
}

Request &Request::add(Tag tag, const char *name, int value)
{
    attribute(tag, name, tag == Boolean ? QByteArray(1, char(value ? 1 : 0)) : big<qint32>(value));
    return *this;
}

Request &Request::add(Tag tag, const char *name, const QStringList &values)
{
    for (qsizetype i = 0; i < values.size(); ++i) attribute(tag, i ? QByteArray() : QByteArray(name), values[i].toUtf8());
    return *this;
}

QList<Attributes> Reply::all(quint8 tag) const
{
    QList<Attributes> out;
    for (const Group &g : groups) if (g.tag == tag) out << g.attributes;
    return out;
}

static QVariant value(quint8 tag, const QByteArray &v)
{
    switch (tag) {
    case Integer: case Enum: return v.size() == 4 ? QVariant(qFromBigEndian<qint32>(v.constData())) : QVariant();
    case Boolean: return v.size() == 1 ? QVariant(v[0] != 0) : QVariant();
    case 0x35: case 0x36: {                                             // tekst z językiem: długość, język, długość, tekst
        if (v.size() < 4) return {};
        const int lang = qFromBigEndian<quint16>(v.constData());
        return v.size() >= lang + 4 ? QVariant(QString::fromUtf8(v.mid(lang + 4))) : QVariant();
    }
    default: return tag >= 0x40 && tag < 0x60 ? QVariant(QString::fromUtf8(v)) : QVariant();
    }
}

bool parse(const QByteArray &d, Reply *reply)
{
    if (d.size() < 9) return false;
    reply->status = qFromBigEndian<quint16>(d.constData() + 2);
    reply->groups.clear();
    qsizetype at = 8;
    QString last;
    const auto chunk = [&](QByteArray *out) {
        if (at + 2 > d.size()) return false;
        const int n = qFromBigEndian<quint16>(d.constData() + at);
        if (at + 2 + n > d.size()) return false;
        *out = d.mid(at + 2, n);
        at += 2 + n;
        return true;
    };
    while (at < d.size()) {
        const quint8 tag = quint8(d[at++]);
        if (tag == End) return true;
        if (tag < 0x10) { reply->groups << Group { tag, {} }; last.clear(); continue; }
        QByteArray name, v;
        if (!chunk(&name) || !chunk(&v) || reply->groups.isEmpty()) return false;
        if (!name.isEmpty()) last = QString::fromUtf8(name);
        // wartości „brak” (0x10–0x1f) zostawiają pusty atrybut
        QVariantList &list = reply->groups.last().attributes[last];
        if (const QVariant x = value(tag, v); x.isValid()) list << x;
    }
    return false;                                                       // ucięta odpowiedź
}

bool parseHttp(const QByteArray &raw, bool closed, int *status, QByteArray *body)
{
    qsizetype start = 0;
    for (;;) {
        const qsizetype end = raw.indexOf("\r\n\r\n", start);
        if (end < 0) return false;
        const QList<QByteArray> lines = raw.mid(start, end - start).split('\n');
        *status = lines.first().split(' ').value(1).toInt();
        start = end + 4;
        if (*status == 100) continue;                                   // „Continue” przed właściwą odpowiedzią
        qint64 length = -1;
        bool chunked = false;
        for (const QByteArray &l : lines) {
            const QByteArray h = l.trimmed().toLower();
            if (h.startsWith("content-length:")) length = h.mid(15).trimmed().toLongLong();
            else if (h.startsWith("transfer-encoding:")) chunked = h.contains("chunked");
        }
        body->clear();
        if (!chunked) {
            *body = length >= 0 ? raw.mid(start, length) : raw.mid(start);
            return length >= 0 ? raw.size() - start >= length : closed;
        }
        for (;;) {
            const qsizetype eol = raw.indexOf("\r\n", start);
            if (eol < 0) return false;
            bool ok = false;
            const qint64 n = raw.mid(start, eol - start).split(';').first().trimmed().toLongLong(&ok, 16);
            if (!ok || n < 0) return false;
            if (n == 0) return true;
            if (raw.size() - eol - 2 < n) return false;
            *body += raw.mid(eol + 2, n);
            start = eol + 2 + n + 2;
        }
    }
}

QString socketPath()
{
    const QString own = qEnvironmentVariable("CUPS_SERVER");
    if (own.startsWith(QLatin1Char('/'))) return QFile::exists(own) ? own : QString();
    for (const char *p : { "/run/cups/cups.sock", "/var/run/cups/cups.sock" }) if (QFile::exists(QLatin1String(p))) return QLatin1String(p);
    return {};
}

Reply send(const QString &path, const Request &request, const QByteArray &document)
{
    Reply reply;
    const QByteArray socketFile = QFile::encodeName(socketPath());
    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    if (socketFile.isEmpty() || size_t(socketFile.size()) >= sizeof address.sun_path) return reply;
    std::memcpy(address.sun_path, socketFile.constData(), size_t(socketFile.size()));
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return reply;
    const timeval limit { 15, 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0) {
        const QByteArray body = request.data();
        QByteArray out = "POST " + path.toUtf8() + " HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/ipp\r\nConnection: close\r\nContent-Length: "
                         + QByteArray::number(body.size() + document.size()) + "\r\n";
        // CUPS sprawdza przez gniazdo, kto pyta – hasło niepotrzebne
        char buffer[1024];
        passwd entry, *pw = nullptr;
        if (getpwuid_r(getuid(), &entry, buffer, sizeof buffer, &pw) == 0 && pw) out += "Authorization: PeerCred " + QByteArray(pw->pw_name) + "\r\n";
        out += "\r\n" + body + document;
        bool ok = true;
        for (qsizetype at = 0; ok && at < out.size();) {
            const ssize_t n = ::send(fd, out.constData() + at, size_t(out.size() - at), MSG_NOSIGNAL);
            if (n > 0) at += n; else ok = false;
        }
        // także po nieudanym wysłaniu: odmowa (401) przychodzi, zanim serwer odbierze cały dokument
        QByteArray raw, answer;
        char part[16384];
        int http = 0;
        for (;;) {
            const ssize_t n = ::recv(fd, part, sizeof part, 0);
            if (n > 0) raw.append(part, n);
            const bool whole = parseHttp(raw, n == 0, &http, &answer);
            if (whole) { reply.http = http; parse(answer, &reply); break; }
            if (n <= 0 || raw.size() > 16 * 1024 * 1024) break;
        }
    }
    ::close(fd);
    return reply;
}

} // namespace Ipp
