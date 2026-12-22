#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariant>

// IPP (RFC 8010/8011) przez lokalne gniazdo CUPS: tyle, ile trzeba do listy drukarek, kolejki i wydruku strony testowej.
namespace Ipp {

enum Tag : quint8 { Operation = 0x01, Job = 0x02, End = 0x03, Printer = 0x04, Integer = 0x21, Boolean = 0x22, Enum = 0x23,
                    Text = 0x41, Name = 0x42, Keyword = 0x44, Uri = 0x45, Charset = 0x47, Language = 0x48, Mime = 0x49 };
enum Op : quint16 { PrintJob = 0x0002, CancelJob = 0x0008, GetJobs = 0x000A, GetDefault = 0x4001, GetPrinters = 0x4002 };

class Request
{
public:
    explicit Request(quint16 op);
    Request &add(Tag tag, const char *name, const QString &value);
    Request &add(Tag tag, const char *name, int value);                 // Integer, Enum, Boolean
    Request &add(Tag tag, const char *name, const QStringList &values);
    QByteArray data() const { return m_data + char(End); }
private:
    void attribute(Tag tag, const QByteArray &name, const QByteArray &value);
    QByteArray m_data;
};

using Attributes = QMap<QString, QVariantList>;                         // każdy atrybut IPP może mieć wiele wartości
struct Group { quint8 tag = 0; Attributes attributes; };
struct Reply {
    int http = 0;                       // 0 = brak połączenia
    int status = -1;                    // status IPP; < 0x100 = powodzenie
    QList<Group> groups;
    bool ok() const { return http == 200 && status >= 0 && status < 0x100; }
    bool forbidden() const { return http == 401 || http == 403 || status == 0x401 || status == 0x402 || status == 0x403; }
    QList<Attributes> all(quint8 tag) const;
};

bool parse(const QByteArray &data, Reply *reply);
// Odpowiedź HTTP: true, gdy jest cała (closed = serwer zamknął połączenie)
bool parseHttp(const QByteArray &raw, bool closed, int *status, QByteArray *body);

QString socketPath();                                                   // "" = brak gniazda (CUPS nie działa albo go nie ma)
// Blokuje (do kilkunastu sekund) – tylko poza wątkiem okna
Reply send(const QString &path, const Request &request, const QByteArray &document = {});

} // namespace Ipp
