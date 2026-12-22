#include "search.h"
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
        return QLocale(QLocale::Polish).toString(qint64(r)).replace(QChar(0x00A0), QLatin1Char(' '));
    QString t = QLocale(QLocale::Polish).toString(v, 'g', 12);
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
    { "Układ klawiatury", "Klawiatura", "keyboard", "keyboard", "uklad klawiatura jezyk pisania polski us dodaj" },
    { "Przełączanie układów", "Klawiatura", "keyboard", "keyboard", "skrot alt shift caps lock przelacz" },
    { "Powtarzanie klawiszy", "Klawiatura", "keyboard", "keyboard", "powtarzanie klawisze opoznienie tempo przytrzymanie" },
    { "Num Lock po zalogowaniu", "Klawiatura", "keyboard", "keyboard", "num lock numlock klawiatura numeryczna cyfry" },
    { "Klawisz Compose", "Klawiatura", "keyboard", "keyboard", "compose skladanie znakow akcenty znaki specjalne" },
    { "Klawisz Caps Lock", "Klawiatura", "keyboard", "keyboard", "caps lock ctrl escape zamiana" },
    { "Szybkość myszy", "Mysz i gładzik", "mouse", "mouse", "mysz myszka szybkosc predkosc wskaznik kursor przyspieszenie leworeczny przyciski" },
    { "Gładzik", "Mysz i gładzik", "mouse", "touchpad", "gladzik touchpad stukniecie klikniecie szybkosc pisanie" },
    { "Kierunek przewijania", "Mysz i gładzik", "mouse", "mouse", "przewijanie naturalne kolko kierunek odwrotne scroll" },
    { "Data i godzina", "Data i czas", "datetime", "clock", "czas zegar godzina ustaw synchronizacja ntp internet" },
    { "Strefa czasowa", "Data i czas", "datetime", "clock", "strefa czas miasto utc" },
    { "Format zegara", "Data i czas", "datetime", "clock", "zegar 12 24 godziny am pm sekundy format daty kalendarz tydzien" },
    { "Tryb jasny i ciemny", "Wygląd", "appearance", "appearance", "ciemny jasny motyw dark light tryb nocny" },
    { "Kolor akcentu", "Wygląd", "appearance", "appearance", "akcent kolor barwa" },
    { "Skróty klawiszowe", "Skróty klawiszowe", "shortcuts", "keyboard", "skroty klawiszowe klawisze kombinacja super wlasny skrot program polecenie" },
    { "Pulpity wirtualne", "Wygląd", "appearance", "monitors", "pulpity wirtualne obszary robocze workspace" },
    { "Język systemu", "Język i region", "language", "language", "jezyk region locale format daty" },
    { "Styl programów Qt i GTK", "Motywy aplikacji", "themes", "themes", "motyw styl qt gtk kde breeze adwaita" },
    { "Motyw ikon", "Motywy aplikacji", "themes", "themes", "ikony motyw ikon papirus breeze" },
    { "Rozdzielczość ekranu", "Wyświetlacz", "display", "display", "rozdzielczosc ekran monitor odswiezanie hz" },
    { "Kilka monitorów", "Wyświetlacz", "display", "monitors", "monitory ekrany drugi monitor uklad ekran glowny" },
    { "Skala interfejsu", "Wyświetlacz", "display", "display", "skala skalowanie powiekszenie dpi hidpi" },
    { "Światło nocne", "Wyświetlacz", "display", "moon", "swiatlo nocne niebieskie cieple barwy noc" },
    { "Tryb tabletu", "Gesty i tablet", "gestures", "tablet", "tablet tryb tabletu 2 w 1 dotyk" },
    { "Gesty", "Gesty i tablet", "gestures", "gestures", "gesty gladzik touchpad dotyk palce czulosc" },
    { "Udostępnianie ekranu", "Udostępnianie ekranu", "screenshare", "screenshare", "udostepnianie nagrywanie obs transmisja portal" },
    { "Głośność i urządzenia dźwięku", "Dźwięk", "sound", "sound", "dzwiek glosnosc glosniki sluchawki audio" },
    { "Powiadomienia i „Nie przeszkadzaj”", "Powiadomienia", "notifications", "bell", "powiadomienia dymki cisza nie przeszkadzaj dzwieki reguly programow" },
    { "Mikrofon", "Dźwięk", "sound", "microphone", "mikrofon wejscie nagrywanie" },
    { "Blokada ekranu", "Blokada i zasilanie", "power", "lock", "blokada haslo blokuj ekran" },
    { "Wygaszanie ekranu", "Blokada i zasilanie", "power", "display", "wygaszanie wylacz ekran bezczynnosc" },
    { "Słaba bateria", "Blokada i zasilanie", "power", "power", "slaba bateria krytyczna uspij uspienie rozladowana" },
    { "Usypianie i hibernacja", "Blokada i zasilanie", "power", "moon", "usypianie uspij uspienie hibernacja hibernuj automatyczne bezczynnosc sen" },
    { "Przycisk zasilania i pokrywa", "Blokada i zasilanie", "power", "power", "przycisk zasilania pokrywa klapa laptopa zamkniecie wylacznik" },
    { "Tryb zasilania", "Blokada i zasilanie", "power", "power", "zasilanie bateria oszczedzanie wydajnosc energia" },
    { "Hasło konta", "Użytkownicy", "users", "lock", "haslo konta zmien haslo uzytkownik" },
    { "Obraz konta", "Użytkownicy", "users", "user", "obraz konta awatar avatar zdjecie uzytkownik" },
    { "Dodaj konto użytkownika", "Użytkownicy", "users", "user", "uzytkownicy konta nowe konto dodaj administrator przelacz uzytkownika" },
    { "Portfel haseł", "Użytkownicy", "users", "lock", "portfel hasel kwallet magazyn hasel keyring" },
    { "Odcisk palca", "Użytkownicy", "users", "fingerprint", "odcisk palca czytnik linii papilarnych fingerprint" },
    { "Bluetooth", "Bluetooth", "bluetooth", "bluetooth", "bluetooth sluchawki parowanie urzadzenia" },
    { "Czcionki", "Czcionki", "fonts", "fonts", "czcionka font kroj pisma rozmiar tekstu" },
    { "Kursor myszy (wygląd)", "Motywy aplikacji", "themes", "themes", "kursor wskaznik strzalka motyw rozmiar" },
    { "Miejsce na dysku", "Miejsce na dysku", "storage", "storage", "dysk wolne miejsce zajetosc kosz oproznij" },
    { "Aktualizacje", "Aktualizacje", "updates", "updates", "aktualizacja aktualizacje update pakiety flatpak" },
    { "Prywatność", "Prywatność", "privacy", "privacy", "prywatnosc uprawnienia kamera mikrofon dostep zgody" },
    { "Położenie (lokalizacja)", "Prywatność", "privacy", "location", "lokalizacja polozenie gps geolokalizacja mapa" },
    { "Uprawnienia programów z Flatpaka", "Prywatność", "privacy", "privacy", "flatpak flatseal uprawnienia programy pliki siec" },
    { "Drukarki", "Drukarki", "printers", "printer", "drukarki drukarka drukowanie wydruk kolejka cups tusz toner dodaj" },
    { "Wi-Fi", "Sieć", "network", "network", "wifi wi fi siec internet haslo polaczenie vpn wireguard openvpn adres ip dns kabel eduroam" },
    { "Domyślna przeglądarka", "Domyślne aplikacje", "defaults", "defaults", "domyslne przegladarka poczta otwieraj aplikacje" },
    { "Pendrive'y i dyski", "Domyślne aplikacje", "defaults", "usb", "pendrive dysk nosnik usb karta montowanie automatyczne" },
    { "Programy startowe", "Autostart", "autostart", "autostart", "autostart uruchamianie start programy startowe" },
    { "O systemie", "O systemie", "about", "about", "o systemie wersja komputer procesor pamiec kafel" },
};
}

QVariantList Search::settings(const QString &query, int limit)
{
    const QString q = AppModel::fold(query.trimmed());
    if (q.size() < 2) return {};
    struct Hit { int score; const SettingItem *it; };
    QVector<Hit> hits;
    for (const SettingItem &it : kSettings) {
        const QString title = AppModel::fold(QString::fromUtf8(it.title));
        const QString keys = QString::fromLatin1(it.keys);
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
        out << QVariantMap { { "title", QString::fromUtf8(h.it->title) }, { "detail", QString::fromUtf8(h.it->detail) },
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
