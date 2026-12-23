#include "search.h"
#include "translator.h"
#include "appmodel.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <cmath>
#include <algorithm>

Search::Search(QObject *parent) : QObject(parent), m_root(QDir::homePath()) {}

Search::~Search()
{
    if (m_thread) { m_thread->wait(); delete m_thread; }
}

// ===================== kalkulator =====================
namespace {
struct Parser {
    QString s;
    int i = 0;
    bool ok = true;
    bool sawOperator = false;      // „2” to nie obliczenie; „2+2”, „sqrt 9”, „5%” – tak

    QChar peek() { while (i < s.size() && s[i].isSpace()) ++i; return i < s.size() ? s[i] : QChar(); }
    bool eat(QChar c) { if (peek() == c) { ++i; return true; } return false; }

    double expr() {
        double v = term();
        for (;;) {
            if (eat('+')) { sawOperator = true; v += term(); }
            else if (eat('-') || eat(QChar(0x2212))) { sawOperator = true; v -= term(); }
            else return v;
        }
    }
    double term() {
        double v = power();
        for (;;) {
            const QChar c = peek();
            if (c == '*' || c == QChar(0x00D7) || c == 'x' && nextIsOperand()) { ++i; sawOperator = true; v *= power(); }
            else if (c == '/' || c == QChar(0x00F7) || c == ':') { ++i; sawOperator = true; v /= power(); }
            else if (c == '(') { sawOperator = true; v *= power(); }          // 2(3+4)
            else return v;
        }
    }
    bool nextIsOperand() {                 // „x” jako mnożenie tylko między liczbami: 3x4
        int j = i + 1;
        while (j < s.size() && s[j].isSpace()) ++j;
        return j < s.size() && (s[j].isDigit() || s[j] == '(');
    }
    double power() {
        double b = unary();
        if (eat('^')) { sawOperator = true; return std::pow(b, power()); }     // prawostronnie: 2^3^2 = 2^9
        return b;
    }
    double unary() {
        if (eat('-') || eat(QChar(0x2212))) { sawOperator = true; return -unary(); }
        if (eat('+')) return unary();
        return postfix();
    }
    double postfix() {
        double v = primary();
        for (;;) {
            if (eat('%')) { sawOperator = true; v /= 100.0; }
            else if (eat('!')) {
                sawOperator = true;
                if (v < 0 || v > 170 || v != std::floor(v)) { ok = false; return 0; }
                double f = 1; for (int k = 2; k <= int(v); ++k) f *= k; v = f;
            } else return v;
        }
    }
    double primary() {
        const QChar c = peek();
        if (c.isNull()) { ok = false; return 0; }
        if (eat('(')) { double v = expr(); if (!eat(')')) ok = false; return v; }
        if (c.isDigit() || c == '.' || c == ',') return number();
        if (c.isLetter() || c == QChar(0x03C0) || c == QChar(0x221A)) return named();
        ok = false;
        return 0;
    }
    double number() {
        QString n;
        bool dot = false;
        while (i < s.size() && (s[i].isDigit() || ((s[i] == '.' || s[i] == ',') && !dot))) {
            if (s[i] == '.' || s[i] == ',') { dot = true; n += '.'; } else n += s[i];
            ++i;
        }
        bool good = false;
        const double v = n.toDouble(&good);
        if (!good) ok = false;
        return v;
    }
    double named() {
        if (eat(QChar(0x221A))) { sawOperator = true; return std::sqrt(power()); }      // √9
        if (eat(QChar(0x03C0))) return M_PI;
        QString w;
        while (i < s.size() && s[i].isLetter()) w += s[i++].toLower();
        if (w == QLatin1String("pi")) return M_PI;
        if (w == QLatin1String("e")) return M_E;
        static const QStringList funcs { "sqrt", "pierw", "sin", "cos", "tan", "tg", "ln", "log", "abs", "exp", "asin", "acos", "atan" };
        if (!funcs.contains(w)) { ok = false; return 0; }
        sawOperator = true;
        const bool paren = eat('(');
        double a = paren ? expr() : power();
        if (paren && !eat(')')) ok = false;
        if (w == "sqrt" || w == "pierw") return std::sqrt(a);
        // funkcje trygonometryczne w stopniach (jak w kalkulatorze z Windows w trybie DEG)
        const double rad = a * M_PI / 180.0;
        if (w == "sin") return std::sin(rad);
        if (w == "cos") return std::cos(rad);
        if (w == "tan" || w == "tg") return std::tan(rad);
        if (w == "asin") return std::asin(a) * 180.0 / M_PI;
        if (w == "acos") return std::acos(a) * 180.0 / M_PI;
        if (w == "atan") return std::atan(a) * 180.0 / M_PI;
        if (w == "ln") return std::log(a);
        if (w == "log") return std::log10(a);
        if (w == "abs") return std::fabs(a);
        if (w == "exp") return std::exp(a);
        ok = false;
        return 0;
    }
};

QString formatNumber(double v)
{
    if (std::fabs(v) < 1e-12) v = 0;                       // sin(180) = 1,2e-16 → 0
    const double r = std::round(v);
    if (std::fabs(v - r) < 1e-9 * std::max(1.0, std::fabs(v)) && std::fabs(r) < 1e15)
        return QLocale().toString(qint64(r)).replace(QChar(0x00A0), QLatin1Char(' '));
    QString t = QLocale().toString(v, 'g', 12);
    return t.replace(QChar(0x00A0), QLatin1Char(' '));
}
}

QVariantMap Search::calculate(const QString &expression)
{
    QString e = expression.trimmed();
    if (e.startsWith(QLatin1Char('='))) e.remove(0, 1);
    if (e.isEmpty() || e.size() > 200) return { { "ok", false } };
    Parser p;
    p.s = e;
    const double v = p.expr();
    if (!p.ok || p.peek() != QChar() || !p.sawOperator || std::isnan(v) || std::isinf(v)) return { { "ok", false } };
    return { { "ok", true }, { "value", v }, { "text", formatNumber(v) } };
}

// ===================== ustawienia =====================
namespace {
struct SettingItem { const char *title; const char *detail; const char *page; const char *icon; const char *keys; };
// Pojedyncze opcje aplikacji Ustawienia (strona = --page). Słowa kluczowe bez polskich znaków (porównanie po fold).
const SettingItem kSettings[] = {
    { tlMark("Układ klawiatury"), tlMark("Klawiatura"), "keyboard", "keyboard", tlMark("uklad klawiatura jezyk pisania polski us dodaj") },
    { tlMark("Przełączanie układów"), tlMark("Klawiatura"), "keyboard", "keyboard", tlMark("skrot alt shift caps lock przelacz") },
    { tlMark("Powtarzanie klawiszy"), tlMark("Klawiatura"), "keyboard", "keyboard", tlMark("powtarzanie klawisze opoznienie tempo przytrzymanie") },
    { tlMark("Num Lock po zalogowaniu"), tlMark("Klawiatura"), "keyboard", "keyboard", tlMark("num lock numlock klawiatura numeryczna cyfry") },
    { tlMark("Klawisz Compose"), tlMark("Klawiatura"), "keyboard", "keyboard", tlMark("compose skladanie znakow akcenty znaki specjalne") },
    { tlMark("Klawisz Caps Lock"), tlMark("Klawiatura"), "keyboard", "keyboard", tlMark("caps lock ctrl escape zamiana") },
    { tlMark("Szybkość myszy"), tlMark("Mysz i gładzik"), "mouse", "mouse", tlMark("mysz myszka szybkosc predkosc wskaznik kursor przyspieszenie leworeczny przyciski") },
    { tlMark("Gładzik"), tlMark("Mysz i gładzik"), "mouse", "touchpad", tlMark("gladzik touchpad stukniecie klikniecie szybkosc pisanie") },
    { tlMark("Kierunek przewijania"), tlMark("Mysz i gładzik"), "mouse", "mouse", tlMark("przewijanie naturalne kolko kierunek odwrotne scroll") },
    { tlMark("Data i godzina"), tlMark("Data i czas"), "datetime", "clock", tlMark("czas zegar godzina ustaw synchronizacja ntp internet") },
    { tlMark("Strefa czasowa"), tlMark("Data i czas"), "datetime", "clock", tlMark("strefa czas miasto utc") },
    { tlMark("Format zegara"), tlMark("Data i czas"), "datetime", "clock", tlMark("zegar 12 24 godziny am pm sekundy format daty kalendarz tydzien") },
    { tlMark("Tryb jasny i ciemny"), tlMark("Wygląd"), "appearance", "appearance", tlMark("ciemny jasny motyw dark light tryb nocny") },
    { tlMark("Kolor akcentu"), tlMark("Wygląd"), "appearance", "appearance", tlMark("akcent kolor barwa") },
    { tlMark("Skróty klawiszowe"), tlMark("Skróty klawiszowe"), "shortcuts", "keyboard", tlMark("skroty klawiszowe klawisze kombinacja super wlasny skrot program polecenie") },
    { tlMark("Pulpity wirtualne"), tlMark("Wygląd"), "appearance", "monitors", tlMark("pulpity wirtualne obszary robocze workspace") },
    { tlMark("Język systemu"), tlMark("Język i region"), "language", "language", tlMark("jezyk region locale format daty") },
    { tlMark("Styl programów Qt i GTK"), tlMark("Motywy aplikacji"), "themes", "themes", tlMark("motyw styl qt gtk kde breeze adwaita") },
    { tlMark("Motyw ikon"), tlMark("Motywy aplikacji"), "themes", "themes", tlMark("ikony motyw ikon papirus breeze") },
    { tlMark("Rozdzielczość ekranu"), tlMark("Wyświetlacz"), "display", "display", tlMark("rozdzielczosc ekran monitor odswiezanie hz") },
    { tlMark("Kilka monitorów"), tlMark("Wyświetlacz"), "display", "monitors", tlMark("monitory ekrany drugi monitor uklad ekran glowny") },
    { tlMark("Skala interfejsu"), tlMark("Wyświetlacz"), "display", "display", tlMark("skala skalowanie powiekszenie dpi hidpi") },
    { tlMark("Światło nocne"), tlMark("Wyświetlacz"), "display", "moon", tlMark("swiatlo nocne niebieskie cieple barwy noc") },
    { tlMark("Tryb tabletu"), tlMark("Gesty i tablet"), "gestures", "tablet", tlMark("tablet tryb tabletu 2 w 1 dotyk") },
    { tlMark("Gesty"), tlMark("Gesty i tablet"), "gestures", "gestures", tlMark("gesty gladzik touchpad dotyk palce czulosc") },
    { tlMark("Udostępnianie ekranu"), tlMark("Udostępnianie ekranu"), "screenshare", "screenshare", tlMark("udostepnianie nagrywanie obs transmisja portal") },
    { tlMark("Głośność i urządzenia dźwięku"), tlMark("Dźwięk"), "sound", "sound", tlMark("dzwiek glosnosc glosniki sluchawki audio") },
    { tlMark("Powiadomienia i „Nie przeszkadzaj”"), tlMark("Powiadomienia"), "notifications", "bell", tlMark("powiadomienia dymki cisza nie przeszkadzaj dzwieki reguly programow") },
    { tlMark("Mikrofon"), tlMark("Dźwięk"), "sound", "microphone", tlMark("mikrofon wejscie nagrywanie") },
    { tlMark("Blokada ekranu"), tlMark("Blokada i zasilanie"), "power", "lock", tlMark("blokada haslo blokuj ekran") },
    { tlMark("Wygaszanie ekranu"), tlMark("Blokada i zasilanie"), "power", "display", tlMark("wygaszanie wylacz ekran bezczynnosc") },
    { tlMark("Słaba bateria"), tlMark("Blokada i zasilanie"), "power", "power", tlMark("slaba bateria krytyczna uspij uspienie rozladowana") },
    { tlMark("Usypianie i hibernacja"), tlMark("Blokada i zasilanie"), "power", "moon", tlMark("usypianie uspij uspienie hibernacja hibernuj automatyczne bezczynnosc sen") },
    { tlMark("Przycisk zasilania i pokrywa"), tlMark("Blokada i zasilanie"), "power", "power", tlMark("przycisk zasilania pokrywa klapa laptopa zamkniecie wylacznik") },
    { tlMark("Tryb zasilania"), tlMark("Blokada i zasilanie"), "power", "power", tlMark("zasilanie bateria oszczedzanie wydajnosc energia") },
    { tlMark("Hasło konta"), tlMark("Użytkownicy"), "users", "lock", tlMark("haslo konta zmien haslo uzytkownik") },
    { tlMark("Obraz konta"), tlMark("Użytkownicy"), "users", "user", tlMark("obraz konta awatar avatar zdjecie uzytkownik") },
    { tlMark("Dodaj konto użytkownika"), tlMark("Użytkownicy"), "users", "user", tlMark("uzytkownicy konta nowe konto dodaj administrator przelacz uzytkownika") },
    { tlMark("Portfel haseł"), tlMark("Użytkownicy"), "users", "lock", tlMark("portfel hasel kwallet magazyn hasel keyring") },
    { tlMark("Odcisk palca"), tlMark("Użytkownicy"), "users", "fingerprint", tlMark("odcisk palca czytnik linii papilarnych fingerprint") },
    { tlMark("Bluetooth"), tlMark("Bluetooth"), "bluetooth", "bluetooth", tlMark("bluetooth sluchawki parowanie urzadzenia") },
    { tlMark("Czcionki"), tlMark("Czcionki"), "fonts", "fonts", tlMark("czcionka font kroj pisma rozmiar tekstu") },
    { tlMark("Kursor myszy (wygląd)"), tlMark("Motywy aplikacji"), "themes", "themes", tlMark("kursor wskaznik strzalka motyw rozmiar") },
    { tlMark("Miejsce na dysku"), tlMark("Miejsce na dysku"), "storage", "storage", tlMark("dysk wolne miejsce zajetosc kosz oproznij") },
    { tlMark("Aktualizacje"), tlMark("Aktualizacje"), "updates", "updates", tlMark("aktualizacja aktualizacje update pakiety flatpak") },
    { tlMark("Prywatność"), tlMark("Prywatność"), "privacy", "privacy", tlMark("prywatnosc uprawnienia kamera mikrofon dostep zgody") },
    { tlMark("Położenie (lokalizacja)"), tlMark("Prywatność"), "privacy", "location", tlMark("lokalizacja polozenie gps geolokalizacja mapa") },
    { tlMark("Uprawnienia programów z Flatpaka"), tlMark("Prywatność"), "privacy", "privacy", tlMark("flatpak flatseal uprawnienia programy pliki siec") },
    { tlMark("Lupa"), tlMark("Dostępność"), "accessibility", "zoom", tlMark("lupa powiekszenie powieksz ekran zoom slaby wzrok dostepnosc") },
    { tlMark("Wysoki kontrast"), tlMark("Dostępność"), "accessibility", "accessibility", tlMark("wysoki kontrast czytelnosc slaby wzrok dostepnosc") },
    { tlMark("Mniej animacji"), tlMark("Dostępność"), "accessibility", "accessibility", tlMark("animacje ruch wylacz ogranicz efekty dostepnosc") },
    { tlMark("Klawisze trwałe"), tlMark("Dostępność"), "accessibility", "keyboard", tlMark("klawisze trwale jedna reka shift ctrl alt sticky dostepnosc") },
    { tlMark("Mysz z klawiatury"), tlMark("Dostępność"), "accessibility", "mouse", tlMark("mysz z klawiatury numerycznej strzalki wskaznik bez myszy dostepnosc") },
    { tlMark("Drukarki"), tlMark("Drukarki"), "printers", "printer", tlMark("drukarki drukarka drukowanie wydruk kolejka cups tusz toner dodaj") },
    { tlMark("Wi-Fi"), tlMark("Sieć"), "network", "network", tlMark("wifi wi fi siec internet haslo polaczenie vpn wireguard openvpn adres ip dns kabel eduroam") },
    { tlMark("Domyślna przeglądarka"), tlMark("Domyślne aplikacje"), "defaults", "defaults", tlMark("domyslne przegladarka poczta otwieraj aplikacje") },
    { tlMark("Pendrive'y i dyski"), tlMark("Domyślne aplikacje"), "defaults", "usb", tlMark("pendrive dysk nosnik usb karta montowanie automatyczne") },
    { tlMark("Programy startowe"), tlMark("Autostart"), "autostart", "autostart", tlMark("autostart uruchamianie start programy startowe") },
    { tlMark("Przywracanie okien"), tlMark("Autostart"), "autostart", "autostart", tlMark("przywracanie okien otwarte programy po zalogowaniu poprzednia sesja") },
    { tlMark("O systemie"), tlMark("O systemie"), "about", "about", tlMark("o systemie wersja komputer procesor pamiec kafel") },
};
}

QVariantList Search::settings(const QString &query, int limit)
{
    const QString q = AppModel::fold(query.trimmed());
    if (q.size() < 2) return {};
    struct Hit { int score; const SettingItem *it; };
    QVector<Hit> hits;
    for (const SettingItem &it : kSettings) {
        const QString title = AppModel::fold(tl(it.title));
        const QString keys = AppModel::fold(tl(it.keys));
        int score = 0;
        if (title.startsWith(q)) score = 4;
        else if (title.contains(QLatin1Char(' ') + q)) score = 3;
        else if ((QLatin1Char(' ') + keys).contains(QLatin1Char(' ') + q)) score = 2;
        else if (title.contains(q) || keys.contains(q)) score = 1;
        if (score) hits.append({ score, &it });
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.score > b.score; });
    QVariantList out;
    for (const Hit &h : std::as_const(hits)) {
        if (out.size() >= limit) break;
        out << QVariantMap { { "title", tl(h.it->title) }, { "detail", tl(h.it->detail) },
                             { "page", QString::fromLatin1(h.it->page) }, { "icon", QString::fromLatin1(h.it->icon) } };
    }
    return out;
}

// ===================== pliki =====================
QVector<Search::FileEntry> Search::scan(const QString &root, int maxFiles)
{
    // ostatnio używane (recently-used.xbel): ścieżka -> czas
    QHash<QString, qint64> recent;
    {
        QFile x(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/recently-used.xbel"));
        if (x.open(QIODevice::ReadOnly)) {
            static const QRegularExpression re(QStringLiteral("<bookmark href=\"([^\"]+)\"[^>]*modified=\"([^\"]+)\""));
            const QString data = QString::fromUtf8(x.readAll());
            for (auto it = re.globalMatch(data); it.hasNext();) {
                const auto m = it.next();
                const QUrl u(m.captured(1));
                if (u.isLocalFile())
                    recent.insert(u.toLocalFile(), QDateTime::fromString(m.captured(2), Qt::ISODate).toSecsSinceEpoch());
            }
        }
    }
    // pomijane katalogi: ukryte, kosze, pamięci podręczne i drzewa programistyczne (dużo plików, rzadko szukane)
    static const QSet<QString> skip { "node_modules", "__pycache__", "venv", ".venv", "target", "build", "dist",
                                      "Steam", "snap", "lost+found", "site-packages" };
    QVector<FileEntry> out;
    struct Dir { QString path; int depth; };
    QVector<Dir> stack { { root, 0 } };
    while (!stack.isEmpty() && out.size() < maxFiles) {
        const Dir d = stack.takeLast();
        const QFileInfoList list = QDir(d.path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::NoSort);
        for (const QFileInfo &fi : list) {
            const QString name = fi.fileName();
            if (name.startsWith(QLatin1Char('.'))) continue;
            if (fi.isDir()) {
                if (skip.contains(name) || name.startsWith(QLatin1String("build-")) || d.depth >= 7) continue;
                stack.append({ fi.filePath(), d.depth + 1 });
            }
            FileEntry e;
            e.name = name;
            e.folded = AppModel::fold(name);
            e.path = fi.filePath();
            e.recent = recent.value(e.path, 0);
            out.append(e);
            if (out.size() >= maxFiles) break;
        }
    }
    return out;
}

void Search::refreshFiles(int maxAgeSec)
{
    if (m_thread) return;
    {
        QMutexLocker lock(&m_mutex);
        if (maxAgeSec > 0 && m_builtAt.isValid() && m_builtAt.secsTo(QDateTime::currentDateTimeUtc()) < maxAgeSec) return;
    }
    const QString root = m_root;
    m_thread = QThread::create([this, root] {
        QVector<FileEntry> list = Search::scan(root, 200000);
        QMutexLocker lock(&m_mutex);
        m_pending = std::move(list);
    });
    connect(m_thread, &QThread::finished, this, [this] {
        {
            QMutexLocker lock(&m_mutex);
            m_files = std::move(m_pending);
            m_pending.clear();
            m_builtAt = QDateTime::currentDateTimeUtc();
        }
        m_thread->deleteLater();
        m_thread = nullptr;
        qInfo("kafel: wyszukiwanie: indeks plików – %d", fileCount());
        emit indexChanged();
    });
    m_thread->setPriority(QThread::LowPriority);
    m_thread->start(QThread::LowestPriority);
    emit indexChanged();
}

int Search::fileCount() const
{
    QMutexLocker lock(&m_mutex);
    return int(m_files.size());
}

QVariantList Search::files(const QString &query, int limit) const
{
    const QString q = AppModel::fold(query.trimmed());
    if (q.size() < 2) return {};
    struct Hit { int score; qint64 recent; int len; int idx; };
    QVector<Hit> hits;
    QMutexLocker lock(&m_mutex);
    for (int i = 0; i < m_files.size(); ++i) {
        const FileEntry &f = m_files.at(i);
        const int at = int(f.folded.indexOf(q));
        if (at < 0) continue;
        int score = at == 0 ? 3 : (!f.folded.at(at - 1).isLetterOrNumber() ? 2 : 1);
        if (f.recent) score += 2;
        hits.append({ score, f.recent, int(f.name.size()), i });
    }
    std::sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.recent != b.recent) return a.recent > b.recent;
        return a.len < b.len;
    });
    static QMimeDatabase mimes;
    const QString home = QDir::homePath();
    QVariantList out;
    for (int k = 0; k < hits.size() && out.size() < limit; ++k) {
        const FileEntry &f = m_files.at(hits.at(k).idx);
        QString dir = QFileInfo(f.path).absolutePath();
        if (dir.startsWith(home)) dir = QStringLiteral("~") + dir.mid(home.size());
        const QMimeType mt = mimes.mimeTypeForFile(f.path, QMimeDatabase::MatchExtension);
        const bool isDir = QFileInfo(f.path).isDir();
        out << QVariantMap { { "name", f.name }, { "path", f.path }, { "dir", dir },
                             { "icon", isDir ? QStringLiteral("folder") : mt.iconName() },
                             { "fallbackIcon", isDir ? QStringLiteral("folder") : mt.genericIconName() } };
    }
    return out;
}

// ===================== polecenie =====================
QStringList Search::splitWords(const QString &commandLine)
{
    QStringList out;
    QString word;
    bool inWord = false;
    enum { None, Single, Double } quote = None;
    for (int i = 0; i < commandLine.size(); ++i) {
        const QChar c = commandLine.at(i);
        if (quote == Single) {
            if (c == QLatin1Char('\'')) quote = None;
            else word += c;
        } else if (quote == Double) {
            if (c == QLatin1Char('"')) {
                quote = None;
            } else if (c == QLatin1Char('\\') && i + 1 < commandLine.size()
                       && QStringLiteral("\"\\$`").contains(commandLine.at(i + 1))) {
                word += commandLine.at(++i);
            } else {
                word += c;
            }
        } else if (c.isSpace()) {
            if (inWord) { out << word; word.clear(); inWord = false; }
        } else {
            inWord = true;
            if (c == QLatin1Char('\'')) quote = Single;
            else if (c == QLatin1Char('"')) quote = Double;
            else if (c == QLatin1Char('\\') && i + 1 < commandLine.size()) word += commandLine.at(++i);
            else word += c;
        }
    }
    if (quote != None) return {};
    if (inWord) out << word;
    return out;
}

QString Search::command(const QString &query)
{
    const QString q = query.trimmed();
    if (q.isEmpty() || q.size() > 300) return {};
    const QString first = splitWords(q).value(0);
    if (first.isEmpty()) return {};
    if (first.contains(QLatin1Char('/'))) return QFileInfo(first).isExecutable() && QFileInfo(first).isFile() ? first : QString();
    return QStandardPaths::findExecutable(first);
}
