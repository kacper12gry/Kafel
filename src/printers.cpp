#include "printers.h"
#include "distro.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLocale>
#include <QPainter>
#include <QPdfWriter>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <pwd.h>
#include <thread>
#include <unistd.h>

using Ipp::Request;
using Ipp::Reply;

namespace {
QString me()
{
    const passwd *pw = getpwuid(getuid());
    return pw ? QString::fromLocal8Bit(pw->pw_name) : QString();
}

QString tool(const QString &name)
{
    const QString p = QStandardPaths::findExecutable(name);
    return p.isEmpty() ? QStandardPaths::findExecutable(name, { QStringLiteral("/usr/sbin"), QStringLiteral("/sbin"), QStringLiteral("/usr/local/sbin") }) : p;
}

QString text(const Ipp::Attributes &a, const char *name) { return a.value(QLatin1String(name)).value(0).toString(); }
int number(const Ipp::Attributes &a, const char *name, int def = 0) { const QVariant v = a.value(QLatin1String(name)).value(0); return v.isValid() ? v.toInt() : def; }
QString encoded(const QString &name) { return QString::fromLatin1(QUrl::toPercentEncoding(name)); }

struct State { Reply printers, jobs, def; bool connected = false; };
}

Printers::Printers(QObject *parent) : QObject(parent)
{
    m_poll.setInterval(3000);
    connect(&m_poll, &QTimer::timeout, this, &Printers::refresh);
}

QString Printers::command() const { return Distro::installCommand({ QStringLiteral("cups") }); }

void Printers::setActive(bool on)
{
    if (on == m_active) return;
    m_active = on;
    if (on) { refresh(); m_poll.start(); } else m_poll.stop();
    emit activeChanged();
}

void Printers::background(std::function<Reply()> work, std::function<void(const Reply &)> done)
{
    std::thread([self = QPointer<Printers>(this), work = std::move(work), done = std::move(done)] {
        const Reply r = work();
        if (auto *app = QCoreApplication::instance()) QMetaObject::invokeMethod(app, [self, done, r] { if (self) done(r); }, Qt::QueuedConnection);
    }).detach();
}

void Printers::refresh()
{
    if (m_refreshing) { m_again = true; return; }
    if (Ipp::socketPath().isEmpty()) {
        const QString s = tool(QStringLiteral("lpadmin")).isEmpty() ? QStringLiteral("missing") : QStringLiteral("stopped");
        if (s != m_state || !m_printers.isEmpty()) { m_state = s; m_printers.clear(); m_jobs.clear(); emit changed(); }
        return;
    }
    m_refreshing = true;
    auto all = std::make_shared<State>();
    background([all] {
        Request p(Ipp::GetPrinters);
        p.add(Ipp::Keyword, "requested-attributes", QStringList { "printer-name", "printer-info", "printer-location", "printer-make-and-model", "printer-state",
              "printer-state-reasons", "printer-is-accepting-jobs", "printer-type", "printer-is-temporary", "device-uri", "marker-names", "marker-levels", "marker-colors" });
        all->printers = Ipp::send(QStringLiteral("/"), p);
        if (all->printers.http == 0) return Reply();
        all->def = Ipp::send(QStringLiteral("/"), Request(Ipp::GetDefault).add(Ipp::Keyword, "requested-attributes", QStringLiteral("printer-name")));
        Request j(Ipp::GetJobs);
        j.add(Ipp::Uri, "printer-uri", QStringLiteral("ipp://localhost/")).add(Ipp::Keyword, "which-jobs", QStringLiteral("not-completed"))
         .add(Ipp::Keyword, "requested-attributes", QStringList { "job-id", "job-name", "job-printer-uri", "job-state", "job-originating-user-name",
              "time-at-creation", "job-k-octets", "job-media-sheets-completed" });
        all->jobs = Ipp::send(QStringLiteral("/"), j);
        all->connected = true;
        return Reply();
    }, [this, all](const Reply &) {
        m_refreshing = false;
        QString def;
        QFile f(QDir::homePath() + QStringLiteral("/.cups/lpoptions"));
        if (f.open(QIODevice::ReadOnly)) def = userDefault(QString::fromUtf8(f.readAll()));
        QVariantList printers = parsePrinters(all->printers, def);
        // domyślna użytkownika mogła zniknąć – wtedy obowiązuje systemowa
        if (std::none_of(printers.cbegin(), printers.cend(), [](const QVariant &v) { return v.toMap().value(QStringLiteral("isDefault")).toBool(); }))
            printers = parsePrinters(all->printers, all->def.all(Ipp::Printer).value(0).value(QStringLiteral("printer-name")).value(0).toString());
        const QVariantList jobs = parseJobs(all->jobs, me());
        const QString state = all->connected ? QStringLiteral("ready") : QStringLiteral("stopped");
        if (state != m_state || printers != m_printers || jobs != m_jobs) {      // bez potrzeby nie: lista gubiłaby kliknięcia
            m_state = state; m_printers = printers; m_jobs = jobs;
            emit changed();
        }
        if (m_again) { m_again = false; refresh(); }
    });
}

QString Printers::reasonText(const QString &reason)
{
    static const QHash<QString, QString> known {
        { "media-empty", "Brak papieru" }, { "media-needed", "Brak papieru" }, { "media-low", "Mało papieru" }, { "media-jam", "Zacięty papier" },
        { "toner-low", "Mało tonera" }, { "toner-empty", "Brak tonera" }, { "marker-supply-low", "Mało tuszu" }, { "marker-supply-empty", "Brak tuszu" },
        { "marker-waste-almost-full", "Pojemnik na zużyty tusz prawie pełny" }, { "marker-waste-full", "Pojemnik na zużyty tusz pełny" },
        { "cover-open", "Otwarta pokrywa" }, { "door-open", "Otwarta pokrywa" }, { "interlock-open", "Otwarta pokrywa" },
        { "input-tray-missing", "Brak podajnika" }, { "output-tray-missing", "Brak tacy odbiorczej" }, { "output-area-full", "Pełna taca odbiorcza" },
        { "offline", "Drukarka nie odpowiada" }, { "shutdown", "Drukarka wyłączona" }, { "timed-out", "Drukarka nie odpowiada" },
        { "connecting-to-device", "Łączenie z drukarką" }, { "paused", "Wstrzymana" }, { "moving-to-paused", "Wstrzymywanie" },
        { "cups-missing-filter", "Brak części sterownika" }, { "cups-insecure-filter", "Sterownik ma złe uprawnienia plików" },
        { "cups-ipp-missing-get-printer-attributes", "Drukarka nie odpowiada poprawnie" },
    };
    static const QRegularExpression level(QStringLiteral("-(error|warning|report)$"));
    return known.value(QString(reason).remove(level));
}

QVariantList Printers::parsePrinters(const Reply &r, const QString &defaultName)
{
    QVariantList out;
    for (const Ipp::Attributes &a : r.all(Ipp::Printer)) {
        const QString name = text(a, "printer-name");
        if (name.isEmpty()) continue;
        QStringList problems;
        for (const QVariant &v : a.value(QStringLiteral("printer-state-reasons"))) {
            const QString t = reasonText(v.toString());
            if (!t.isEmpty() && !problems.contains(t)) problems << t;
        }
        const int s = number(a, "printer-state", 3);
        const bool accepting = number(a, "printer-is-accepting-jobs", 1);
        QStringList detail { s == 5 ? QStringLiteral("Wstrzymana") : s == 4 ? QStringLiteral("Drukuje") : QStringLiteral("Gotowa") };
        if (s == 3 && !problems.isEmpty()) detail.clear();              // „Gotowa, brak papieru” byłoby sprzeczne
        for (const QString &p : std::as_const(problems)) if (!detail.contains(p)) detail << p;
        if (!accepting) detail << QStringLiteral("nie przyjmuje nowych wydruków");
        QVariantList supplies;
        const QVariantList names = a.value(QStringLiteral("marker-names")), levels = a.value(QStringLiteral("marker-levels")), colors = a.value(QStringLiteral("marker-colors"));
        for (qsizetype i = 0; i < names.size() && i < levels.size(); ++i)
            if (const int l = levels[i].toInt(); l >= 0 && l <= 100)    // ujemne = drukarka nie wie
                supplies << QVariantMap { { "name", names[i] }, { "level", l }, { "color", colors.value(i).toString().section(QLatin1Char('#'), 0, 1).left(7) } };
        const int type = number(a, "printer-type");
        const QString info = text(a, "printer-info");
        out << QVariantMap { { "id", name }, { "title", info.isEmpty() ? name : info }, { "detail", detail.join(QStringLiteral(" · ")) },
                             { "model", text(a, "printer-make-and-model") }, { "location", text(a, "printer-location") }, { "uri", text(a, "device-uri") },
                             { "paused", s == 5 || !accepting }, { "problem", s == 5 || !problems.isEmpty() || !accepting }, { "isDefault", name == defaultName },
                             { "isClass", (type & 1) != 0 }, { "automatic", number(a, "printer-is-temporary") != 0 }, { "supplies", supplies } };
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return QString::localeAwareCompare(a.toMap().value(QStringLiteral("title")).toString(), b.toMap().value(QStringLiteral("title")).toString()) < 0; });
    return out;
}

QVariantList Printers::parseJobs(const Reply &r, const QString &user)
{
    QVariantList out;
    for (const Ipp::Attributes &a : r.all(Ipp::Job)) {
        const int id = number(a, "job-id"), s = number(a, "job-state", 3), sheets = number(a, "job-media-sheets-completed");
        if (!id) continue;
        const QString owner = text(a, "job-originating-user-name"), title = text(a, "job-name");
        QStringList detail { s == 5 ? (sheets > 0 ? QStringLiteral("Drukowanie, gotowe strony: %1").arg(sheets) : QStringLiteral("Drukowanie"))
                             : s == 4 ? QStringLiteral("Wstrzymany") : s == 6 ? QStringLiteral("Zatrzymany") : QStringLiteral("Czeka") };
        if (const int kb = number(a, "job-k-octets"); kb > 0) detail << QLocale().formattedDataSize(qint64(kb) * 1024, 1, QLocale::DataSizeTraditionalFormat);
        if (const int t = number(a, "time-at-creation"); t > 0) detail << QLocale().toString(QDateTime::fromSecsSinceEpoch(t), QStringLiteral("d MMM, HH:mm"));
        if (!owner.isEmpty() && owner != user) detail << owner;
        out << QVariantMap { { "id", id }, { "title", title.isEmpty() || title == QLatin1String("Withheld") ? QStringLiteral("Wydruk %1").arg(id) : title },
                             { "detail", detail.join(QStringLiteral(" · ")) }, { "mine", owner == user },
                             { "printer", QUrl::fromPercentEncoding(text(a, "job-printer-uri").section(QLatin1Char('/'), -1).toUtf8()) } };
    }
    return out;
}

QVariantList Printers::parseDevices(const QString &lpinfo)
{
    // Bloki „Device: uri = …”, dalej wcięte „klucz = wartość”. Ta sama drukarka sieciowa ogłasza się kilka razy (ipp, ipps, lpd,
    // socket) – zostaje wpis, który działa bez sterownika.
    QList<QMap<QString, QString>> found;
    for (const QString &line : lpinfo.split(QLatin1Char('\n'))) {
        QString l = line.trimmed();
        if (l.startsWith(QLatin1String("Device:"))) { found << QMap<QString, QString>(); l = l.mid(7).trimmed(); }
        const qsizetype eq = l.indexOf(QLatin1String(" ="));
        if (eq > 0 && !found.isEmpty()) found.last().insert(l.left(eq), l.mid(eq + 2).trimmed());
    }
    static const QRegularExpression ippUri(QStringLiteral("^ipps?://|^dnssd://.*\\._ipps?\\._tcp"));
    static const QRegularExpression dnssd(QStringLiteral("^[a-z]+://([^/]+)\\._[a-z-]+\\._(?:tcp|udp)"));       // nazwa ogłaszana w sieci
    QVariantList out;
    QHash<QString, qsizetype> seen;
    for (const auto &d : std::as_const(found)) {
        const QString uri = d.value(QStringLiteral("uri"));
        if (!uri.contains(QLatin1String(":/")) || uri.startsWith(QLatin1String("serial:")) || uri.startsWith(QLatin1String("cups-brf:"))) continue;
        const bool driverless = ippUri.match(uri).hasMatch(), usb = uri.startsWith(QLatin1String("usb:")) || d.value(QStringLiteral("class")) == QLatin1String("direct");
        QString title = d.value(QStringLiteral("info")), model = d.value(QStringLiteral("make-and-model"));
        if (model.compare(QLatin1String("unknown"), Qt::CaseInsensitive) == 0) model.clear();
        if (model.isEmpty() && uri.startsWith(QLatin1String("parallel:"))) continue;       // port bez drukarki
        const QString instance = QUrl::fromPercentEncoding(dnssd.match(uri).captured(1).toUtf8());
        if (!instance.isEmpty()) title = instance;
        if (title.isEmpty() || title == QLatin1String("Unknown")) title = model.isEmpty() ? uri : model;
        QStringList detail { usb ? QStringLiteral("USB") : QStringLiteral("Sieć") };
        if (!model.isEmpty() && model != title) detail << model;
        if (const QString at = d.value(QStringLiteral("location")); !at.isEmpty()) detail << at;
        if (!driverless) detail << QStringLiteral("wymaga sterownika");
        const QVariantMap entry { { "id", uri }, { "label", title }, { "detail", detail.join(QStringLiteral(" · ")) }, { "driverless", driverless }, { "model", model } };
        const QString key = instance.isEmpty() ? uri : instance;
        if (const auto it = seen.constFind(key); it != seen.cend()) {
            if (driverless && !out[*it].toMap().value(QStringLiteral("driverless")).toBool()) out[*it] = entry;
        } else {
            seen.insert(key, out.size());
            out << entry;
        }
    }
    return out;
}

QVariantList Printers::parseDrivers(const QString &lpinfo)
{
    QVariantList out;
    for (const QString &line : lpinfo.split(QLatin1Char('\n'))) {
        const qsizetype sp = line.indexOf(QLatin1Char(' '));
        const QString id = line.left(sp);
        if (sp <= 0 || id == QLatin1String("everywhere") || id.startsWith(QLatin1String("driverless:"))) continue;
        out << QVariantMap { { "id", id }, { "label", line.mid(sp + 1).trimmed() } };
    }
    return out;
}

QString Printers::queueName(const QString &title, const QStringList &used)
{
    // CUPS nie przyjmuje spacji, „/”, „#”, cudzysłowów; litery z ogonkami bez ogonków
    QString base;
    for (const QChar c : QString(title).replace(QChar(0x142), QLatin1Char('l')).replace(QChar(0x141), QLatin1Char('L')).normalized(QString::NormalizationForm_D)) {
        if (c.unicode() < 128 && c.isLetterOrNumber()) base += c;
        else if (c.category() != QChar::Mark_NonSpacing && !base.isEmpty() && !base.endsWith(QLatin1Char('_'))) base += QLatin1Char('_');
    }
    base.truncate(60);
    while (base.endsWith(QLatin1Char('_'))) base.chop(1);
    if (base.isEmpty()) base = QStringLiteral("Drukarka");
    QString name = base;
    for (int i = 2; used.contains(name, Qt::CaseInsensitive); ++i) name = base + QLatin1Char('_') + QString::number(i);
    return name;
}

QString Printers::userDefault(const QString &lpoptions)
{
    static const QRegularExpression re(QStringLiteral("^Default\\s+([^\\s/]+)"), QRegularExpression::MultilineOption);
    return re.match(lpoptions).captured(1);
}

QString Printers::uriFor(const QString &address)
{
    const QString a = address.trimmed();
    static const QRegularExpression full(QStringLiteral("^(ipps?|socket|lpd|https?|smb|usb|dnssd|hp|hpfax):/{1,2}[^\\s/][^\\s]*$")),
                                    host(QStringLiteral("^([A-Za-z0-9][A-Za-z0-9._-]*|\\[[0-9A-Fa-f:.]+\\])(:\\d{1,5})?(/[^\\s]*)?$"));
    if (full.match(a).hasMatch()) return a;
    const auto m = host.match(a);
    if (!m.hasMatch()) return {};
    return QStringLiteral("ipp://") + m.captured(1) + m.captured(2) + (m.captured(3).size() > 1 ? m.captured(3) : QStringLiteral("/ipp/print"));
}

bool Printers::denied(const QString &output)
{
    static const QRegularExpression re(QStringLiteral("forbidden|unauthori[sz]ed|not authori[sz]ed|not permitted|password|permission denied"), QRegularExpression::CaseInsensitiveOption);
    return re.match(output).hasMatch();
}

QString Printers::errorText(const QString &output)
{
    static const QRegularExpression gone(QStringLiteral("unable to (connect|query|locate|create ppd|resolve)|no route|unreachable|refused|timed out|name or service|not respond"),
                                         QRegularExpression::CaseInsensitiveOption);
    if (gone.match(output).hasMatch())
        return QStringLiteral("Drukarka nie odpowiada pod tym adresem albo nie umie drukować bez sterownika. Sprawdź, czy jest włączona, lub wybierz sterownik z listy.");
    for (const QString &l : output.split(QLatin1Char('\n'))) {
        const QString t = l.section(QStringLiteral(": "), 1).trimmed();
        if (!t.isEmpty() && !t.contains(QLatin1String("deprecated"))) return QStringLiteral("CUPS: ") + t;
    }
    return QStringLiteral("CUPS odrzucił zmianę.");
}

void Printers::run(const QString &program, const QStringList &args, bool admin, Done done)
{
    auto *p = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));          // komunikaty rozpoznajemy po angielsku
    p->setProcessEnvironment(env);
    p->setStandardInputFile(QProcess::nullDevice());
    // osobna sesja: bez terminala narzędzia CUPS nie zapytają o hasło na konsoli, tylko od razu zgłoszą odmowę
    p->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
    auto *limit = new QTimer(p);
    limit->setSingleShot(true);
    connect(limit, &QTimer::timeout, p, &QProcess::kill);
    limit->start(admin ? 300000 : 90000);                               // z pkexec: także czas na wpisanie hasła
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus s) {
        p->deleteLater();
        done(s == QProcess::NormalExit ? code : -1, QString::fromUtf8(p->readAllStandardOutput()),
             s == QProcess::NormalExit ? QString::fromUtf8(p->readAllStandardError()) : QStringLiteral("timed out"));
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        done(-2, {}, {});
    });
    const QString path = tool(program);
    if (admin) p->start(tool(QStringLiteral("pkexec")), QStringList { path } + args);
    else p->start(path, args);
}

void Printers::setBusy(const QString &op) { if (op != m_busy) { m_busy = op; emit busyChanged(); } }

void Printers::finish(const QString &op, bool ok, const QString &message)
{
    if (m_busy == op) setBusy({});
    refresh();
    emit finished(op, ok, message);
}

void Printers::change(const QString &op, const QString &program, const QStringList &args, const QString &success)
{
    if (!m_busy.isEmpty()) return;
    setBusy(op);
    const bool first = op == QLatin1String("add") && std::none_of(m_printers.cbegin(), m_printers.cend(), [](const QVariant &v) { return v.toMap().value(QStringLiteral("isDefault")).toBool(); });
    const QString becomesDefault = first ? args.value(1) : QString();
    const auto end = [this, op, success, becomesDefault](bool admin, int code, const QString &err) {
        if (code == 0 && !becomesDefault.isEmpty())                     // pierwsza drukarka: od razu domyślna
            run(QStringLiteral("lpoptions"), { QStringLiteral("-d"), becomesDefault }, false, [this, op, success](int, const QString &, const QString &) { finish(op, true, success); });
        else if (code == 0) finish(op, true, success);
        else if (admin && (code == 126 || code == 127)) finish(op, false, QStringLiteral("Bez hasła administratora nie można tego zmienić."));
        else if (code == -2) finish(op, false, admin ? QStringLiteral("Brak programu pkexec – nie ma jak zapytać o hasło administratora.") : QStringLiteral("Brak narzędzi CUPS. Instalacja: ") + command());
        else finish(op, false, errorText(err));
    };
    run(program, args, false, [=, this](int code, const QString &, const QString &err) {
        if (code > 0 && denied(err)) run(program, args, true, [end](int c, const QString &, const QString &e) { end(true, c, e); });
        else end(false, code, err);
    });
}

void Printers::startService()
{
    if (!m_busy.isEmpty()) return;
    setBusy(QStringLiteral("service"));
    run(QStringLiteral("systemctl"), { QStringLiteral("enable"), QStringLiteral("--now"), QStringLiteral("cups.service") }, true, [this](int code, const QString &, const QString &) {
        finish(QStringLiteral("service"), code == 0, code == 0 ? QStringLiteral("Usługa druku działa.") : QStringLiteral("Nie udało się uruchomić usługi druku (cups.service)."));
    });
}

void Printers::findDevices(bool asAdmin)
{
    if (m_search == QLatin1String("running")) return;
    m_search = QStringLiteral("running");
    m_devices.clear();
    emit devicesChanged();
    run(QStringLiteral("lpinfo"), { QStringLiteral("--timeout"), QStringLiteral("10"), QStringLiteral("-l"), QStringLiteral("-v") }, asAdmin,
        [this](int code, const QString &out, const QString &err) {
            m_devices = parseDevices(out);
            m_search = m_devices.isEmpty() && code != 0 && (denied(err) || code == 126 || code == 127) ? QStringLiteral("denied") : QStringLiteral("done");
            emit devicesChanged();
        });
}

void Printers::loadDrivers()
{
    if (!m_drivers.isEmpty()) return;
    run(QStringLiteral("lpinfo"), { QStringLiteral("-m") }, false, [this](int, const QString &out, const QString &) { m_drivers = parseDrivers(out); emit driversChanged(); });
}

void Printers::add(const QString &uri, const QString &title, const QString &driver)
{
    QStringList used;
    for (const QVariant &v : std::as_const(m_printers)) used << v.toMap().value(QStringLiteral("id")).toString();
    const QString name = queueName(title, used), shown = title.trimmed().isEmpty() ? name : title.trimmed();
    change(QStringLiteral("add"), QStringLiteral("lpadmin"),
           { QStringLiteral("-p"), name, QStringLiteral("-v"), uri, QStringLiteral("-m"), driver.isEmpty() ? QStringLiteral("everywhere") : driver,
             QStringLiteral("-D"), shown, QStringLiteral("-o"), QStringLiteral("printer-is-shared=false"), QStringLiteral("-E") },
           QStringLiteral("Dodano drukarkę „%1”.").arg(shown));
}

void Printers::remove(const QString &name)
{
    change(QStringLiteral("remove"), QStringLiteral("lpadmin"), { QStringLiteral("-x"), name }, QStringLiteral("Drukarka usunięta."));
}

void Printers::setPaused(const QString &name, bool paused)
{
    if (paused) { change(QStringLiteral("pause"), QStringLiteral("cupsdisable"), { name }, QStringLiteral("Drukarka wstrzymana. Wydruki czekają w kolejce.")); return; }
    // jedno polecenie (jedno pytanie o hasło): włącza drukarkę i przyjmowanie wydruków
    change(QStringLiteral("resume"), QStringLiteral("lpadmin"), { QStringLiteral("-p"), name, QStringLiteral("-E") }, QStringLiteral("Drukarka wznowiona."));
}

void Printers::setDefault(const QString &name)
{
    change(QStringLiteral("default"), QStringLiteral("lpoptions"), { QStringLiteral("-d"), name }, QString());
}

QString Printers::resource(const QString &name) const
{
    for (const QVariant &v : m_printers)
        if (const QVariantMap m = v.toMap(); m.value(QStringLiteral("id")) == name && m.value(QStringLiteral("isClass")).toBool()) return QStringLiteral("/classes/") + encoded(name);
    return QStringLiteral("/printers/") + encoded(name);
}

QByteArray Printers::testPage(const QString &printer)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    QPdfWriter pdf(&buffer);
    pdf.setPageSize(QPageSize(QLocale().measurementSystem() == QLocale::ImperialUSSystem ? QPageSize::Letter : QPageSize::A4));
    pdf.setPageMargins(QMarginsF(15, 15, 15, 15), QPageLayout::Millimeter);
    pdf.setTitle(QStringLiteral("Strona testowa Kafla"));
    pdf.setResolution(300);
    QPainter p(&pdf);
    const double mm = 300 / 25.4, w = pdf.width();
    p.setPen(QPen(Qt::black, 0.3 * mm));
    p.drawRect(QRectF(0, 0, w, pdf.height()));                          // ramka przy marginesie: czy nic nie jest ucięte
    QFont f = p.font();
    f.setPointSize(26); p.setFont(f);
    p.drawText(QRectF(10 * mm, 10 * mm, w - 20 * mm, 14 * mm), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Strona testowa"));
    f.setPointSize(11); p.setFont(f);
    p.drawText(QRectF(10 * mm, 27 * mm, w - 20 * mm, 20 * mm), Qt::AlignLeft, printer + QLatin1Char('\n') + QLocale().toString(QDateTime::currentDateTime(), QLocale::LongFormat));
    const struct { const char *name; QColor color; } inks[] = { { "Czarny", Qt::black }, { "Niebieskozielony", QColor(0, 174, 239) }, { "Purpurowy", QColor(236, 0, 140) },
        { "Żółty", QColor(255, 242, 0) }, { "Czerwony", QColor(220, 30, 30) }, { "Zielony", QColor(30, 150, 60) }, { "Niebieski", QColor(30, 60, 200) } };
    double y = 52 * mm;
    for (const auto &ink : inks) {
        p.drawText(QRectF(10 * mm, y, 42 * mm, 9 * mm), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(ink.name));
        const double cell = (w - 65 * mm) / 10;
        for (int i = 0; i < 10; ++i) {
            QColor c = ink.color;
            c.setHsvF(qMax(0.f, c.hsvHueF()), c.hsvSaturationF() * (i + 1) / 10, ink.color == QColor(Qt::black) ? 1.f - (i + 1) / 10.f : 1.f - (1.f - c.valueF()) * (i + 1) / 10);
            p.fillRect(QRectF(55 * mm + i * cell, y, cell, 9 * mm), c);
        }
        y += 12 * mm;
    }
    y += 4 * mm;
    for (const int size : { 6, 8, 10, 14, 20 }) {
        f.setPointSize(size); p.setFont(f);
        p.drawText(QRectF(10 * mm, y, w - 20 * mm, size * 0.6 * mm), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("%1 pt – Zażółć gęślą jaźń").arg(size));
        y += (size * 0.6 + 2) * mm;
    }
    for (int i = 0; i < 12; ++i) {                                      // linie coraz grubsze
        p.setPen(QPen(Qt::black, (0.05 + i * 0.08) * mm));
        p.drawLine(QPointF((12 + i * 5) * mm, y + 4 * mm), QPointF((12 + i * 5) * mm, y + 24 * mm));
    }
    p.end();
    return data;
}

void Printers::printTestPage(const QString &name)
{
    if (!m_busy.isEmpty()) return;
    setBusy(QStringLiteral("test"));
    QString title = name;
    for (const QVariant &v : std::as_const(m_printers)) if (v.toMap().value(QStringLiteral("id")) == name) title = v.toMap().value(QStringLiteral("title")).toString();
    const QByteArray page = testPage(title);
    const QString path = resource(name);
    background([page, path] {
        return Ipp::send(path, Request(Ipp::PrintJob).add(Ipp::Uri, "printer-uri", QStringLiteral("ipp://localhost") + path).add(Ipp::Name, "requesting-user-name", me())
                                   .add(Ipp::Name, "job-name", QStringLiteral("Strona testowa")).add(Ipp::Mime, "document-format", QStringLiteral("application/pdf")), page);
    }, [this](const Reply &r) {
        finish(QStringLiteral("test"), r.ok(), r.ok() ? QStringLiteral("Strona testowa jest w kolejce.")
               : r.status == 0x506 ? QStringLiteral("Drukarka nie przyjmuje teraz wydruków.") : r.forbidden() ? QStringLiteral("CUPS nie pozwala Ci drukować na tej drukarce.")
               : QStringLiteral("CUPS nie przyjął wydruku."));
    });
}

void Printers::cancelJob(int id)
{
    background([id] {
        return Ipp::send(QStringLiteral("/jobs/"), Request(Ipp::CancelJob).add(Ipp::Uri, "job-uri", QStringLiteral("ipp://localhost/jobs/%1").arg(id)).add(Ipp::Name, "requesting-user-name", me()));
    }, [this](const Reply &r) {
        // 0x404: zdążył się wydrukować
        const bool ok = r.ok() || r.status == 0x404 || r.status == 0x406;
        finish(QStringLiteral("cancel"), ok, ok ? QString() : r.forbidden() ? QStringLiteral("To wydruk innej osoby – anuluje go ona albo administrator.") : QStringLiteral("Nie udało się anulować wydruku."));
    });
}
