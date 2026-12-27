#include "appmodel.h"

#include <QCollator>
#include <algorithm>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QColor>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QLocale>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>

namespace {

QStringList applicationDirs()
{
    QStringList dirs;
    QString home = qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + "/.local/share");
    dirs << home + "/applications";
    QString sys = qEnvironmentVariable("XDG_DATA_DIRS", "/usr/local/share:/usr/share");
    for (const QString &d : sys.split(':', Qt::SkipEmptyParts))
        dirs << d + "/applications";
    return dirs;
}

// Minimalny parser sekcji [Desktop Entry] z obsługą kluczy lokalizowanych (Name[pl]).
bool parseDesktopFile(const QString &path, const QString &id, AppEntry &out, bool alsoHidden = false)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    const QString lang = QLocale().name();                    // pl_PL – język Kafla (Translator)
    const QString shortLang = lang.section('_', 0, 0);      // pl
    QHash<QString, QString> kv;
    bool inEntry = false;
    QTextStream ts(&f);
    while (!ts.atEnd()) {
        const QString line = ts.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        if (line.startsWith('[')) {
            inEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inEntry)
            continue;
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }

    auto localized = [&](const QString &key) {
        for (const QString &k : { key + '[' + lang + ']', key + '[' + shortLang + ']', key })
            if (kv.contains(k))
                return kv.value(k);
        return QString();
    };
    auto isTrue = [&](const QString &key) { return kv.value(key).compare("true", Qt::CaseInsensitive) == 0; };

    if (kv.value("Type") != QLatin1String("Application") || (!alsoHidden && isTrue("NoDisplay")) || isTrue("Hidden"))
        return false;
    if (kv.contains("OnlyShowIn") && !kv.value("OnlyShowIn").split(';').contains("Kafel"))
        return false;
    if (kv.value("NotShowIn").split(';').contains("Kafel"))
        return false;
    if (kv.contains("TryExec")) {
        const QString t = kv.value("TryExec");
        if (QFileInfo(t).isAbsolute() ? !QFileInfo(t).isExecutable()
                                      : QStandardPaths::findExecutable(t).isEmpty())
            return false;
    }
    if (kv.value("Exec").isEmpty())
        return false;

    out.id = id;
    out.name = localized("Name");
    out.genericName = localized("GenericName");
    out.comment = localized("Comment");
    out.icon = kv.value("Icon");
    out.exec = kv.value("Exec");
    out.file = path;
    out.wmClass = kv.value("StartupWMClass");
    out.categories = kv.value("Categories").split(';', Qt::SkipEmptyParts);
    out.keywords = localized("Keywords").split(';', Qt::SkipEmptyParts);
    out.terminal = isTrue("Terminal");
    return !out.name.isEmpty();
}

} // namespace

AppModel::AppModel(QObject *parent)
    : QAbstractListModel(parent)
{
    refresh();
}

void AppModel::refresh()
{
    beginResetModel();
    m_apps.clear();
    m_hidden.clear();
    QSet<QString> seen;
    for (const QString &dir : applicationDirs()) {
        QStringList files = QDir(dir).entryList({ "*.desktop" }, QDir::Files);
        // także podkatalogi (skróty programów Wine); w id zamiast '/' jest '-' (spec. desktop-entry)
        for (const QString &sub : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QDirIterator it(dir + '/' + sub, { "*.desktop" }, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
            while (it.hasNext()) files << it.next().mid(dir.size() + 1);
        }
        for (const QString &file : std::as_const(files)) {
            const QString id = file.chopped(8).replace('/', '-');
            if (seen.contains(id))
                continue;
            seen.insert(id); // pierwszy znaleziony (np. w ~/.local) przesłania kolejne
            AppEntry e;
            if (parseDesktopFile(dir + '/' + file, id, e))
                m_apps.append(e);
        }
    }
    QCollator coll(QLocale::system());
    coll.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(m_apps.begin(), m_apps.end(),
              [&](const AppEntry &a, const AppEntry &b) { return coll.compare(a.name, b.name) < 0; });
    endResetModel();
    emit countChanged();
}

int AppModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_apps.size();
}

QVariant AppModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_apps.size())
        return {};
    const AppEntry &e = m_apps.at(index.row());
    switch (role) {
    case IdRole: return e.id;
    case NameRole: return e.name;
    case GenericNameRole: return e.genericName;
    case CommentRole: return e.comment;
    case IconRole: return e.icon;
    case CategoriesRole: return e.categories;
    case LetterRole: return e.name.left(1).toUpper();
    }
    return {};
}

QHash<int, QByteArray> AppModel::roleNames() const
{
    return { { IdRole, "appId" }, { NameRole, "name" }, { GenericNameRole, "genericName" },
             { CommentRole, "comment" }, { IconRole, "icon" }, { CategoriesRole, "categories" },
             { LetterRole, "letter" } };
}

const AppEntry *AppModel::find(const QString &id) const
{
    for (const AppEntry &e : m_apps)
        if (e.id == id)
            return &e;
    return nullptr;
}

QVariantMap AppModel::toMap(const AppEntry &e)
{
    return { { "appId", e.id }, { "name", e.name }, { "genericName", e.genericName },
             { "comment", e.comment }, { "icon", e.icon }, { "categories", e.categories },
             { "letter", e.name.left(1).toUpper() } };
}

QVariantMap AppModel::get(const QString &id) const
{
    const AppEntry *e = find(id);
    return e ? toMap(*e) : QVariantMap();
}

bool AppModel::contains(const QString &id) const
{
    return find(id) != nullptr;
}

QString AppModel::fold(const QString &s)
{
    QString out(s.size(), QChar());
    for (int i = 0; i < s.size(); ++i) {
        QChar c = s.at(i);
        if (c == QChar(0x0141) || c == QChar(0x0142)) c = QLatin1Char('l');           // Ł ł nie rozkładają się w NFD
        else if (c.decompositionTag() == QChar::Canonical) c = c.decomposition().at(0); // ą → a, ż → z, ó → o
        out[i] = c.toLower();
    }
    return out;
}

namespace {
// Pozycja q w tekście: najpierw na początku, potem na początku słowa, potem gdziekolwiek; -1 = brak
int findMatch(const QString &text, const QString &q, int *kind)
{
    if (text.startsWith(q)) { *kind = 0; return 0; }
    for (int i = text.indexOf(q); i > 0; i = text.indexOf(q, i + 1))
        if (!text.at(i - 1).isLetterOrNumber()) { *kind = 1; return i; }
    const int i = text.indexOf(q);
    *kind = 2;
    return i;
}
}

QVariantList AppModel::list(const QString &query, const QVariantMap &usage) const
{
    const QString q = fold(query.trimmed());
    if (q.isEmpty()) {
        QVariantList out;
        for (const AppEntry &e : m_apps) out << toMap(e);
        return out;
    }
    struct Hit { const AppEntry *e; int score; int start; };
    QList<Hit> hits;
    for (const AppEntry &e : m_apps) {
        int kind = 0, score = 0;
        const int inName = findMatch(fold(e.name), q, &kind);
        if (inName >= 0) {
            score = kind == 0 ? 100 : kind == 1 ? 80 : 60;
        } else {
            auto best = [&](const QString &text, int prefixScore, int containsScore) {
                int k = 0;
                if (findMatch(fold(text), q, &k) >= 0) score = qMax(score, k <= 1 ? prefixScore : containsScore);
            };
            best(e.genericName, 50, 35);
            for (const QString &kw : e.keywords) best(kw, 45, 30);
            best(e.exec.section(QLatin1Char(' '), 0, 0).section(QLatin1Char('/'), -1), 40, 20);   // nazwa programu
            best(e.id, 25, 15);
            best(e.comment, 10, 5);
            if (!score) continue;
        }
        score = score * 10 + qMin(usage.value(e.id).toInt(), 9);      // częściej uruchamiane wyżej przy remisie
        hits.append({ &e, score, inName });
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.score > b.score; });
    QVariantList out;
    for (const Hit &h : hits) {
        QVariantMap m = toMap(*h.e);
        m.insert(QStringLiteral("matchStart"), h.start);
        m.insert(QStringLiteral("matchLength"), h.start >= 0 ? q.size() : 0);
        out << m;
    }
    return out;
}

const AppEntry *AppModel::matchAppId(const QString &appId) const
{
    if (appId.isEmpty())
        return nullptr;
    for (const AppEntry &e : m_apps)
        if (e.id.compare(appId, Qt::CaseInsensitive) == 0)
            return &e;
    for (const AppEntry &e : m_apps)
        if (!e.wmClass.isEmpty() && e.wmClass.compare(appId, Qt::CaseInsensitive) == 0)
            return &e;
    for (const AppEntry &e : m_apps) {
        if (e.id.section('.', -1).compare(appId, Qt::CaseInsensitive) == 0)
            return &e;
        const QString bin = QFileInfo(e.exec.section(' ', 0, 0)).fileName();
        if (bin.compare(appId, Qt::CaseInsensitive) == 0)
            return &e;
    }
    return nullptr;
}

// Program spoza menu (NoDisplay), np. usługa KDE Connect: portale podają jego nazwę pliku, a pytanie o zgodę ma pokazać nazwę dla ludzi
AppEntry AppModel::hiddenEntry(const QString &appId) const
{
    if (appId.isEmpty() || appId.contains(QLatin1Char('/'))) return {};
    const auto known = m_hidden.constFind(appId);
    if (known != m_hidden.cend()) return *known;
    AppEntry e;
    const QString file = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, appId + QLatin1String(".desktop"));
    if (file.isEmpty() || !parseDesktopFile(file, appId, e, true)) e = {};
    m_hidden.insert(appId, e);
    return e;
}

QString AppModel::iconForAppId(const QString &appId) const
{
    const AppEntry *e = matchAppId(appId);
    return e ? e->icon : hiddenEntry(appId).icon;
}

QString AppModel::desktopIdForAppId(const QString &appId) const
{
    const AppEntry *e = matchAppId(appId);
    return e ? e->id : QString();
}

QString AppModel::idForAutostart(const QString &file, const QString &executable) const
{
    const QString stem = file.endsWith(QLatin1String(".desktop")) ? file.chopped(8) : file;
    if (find(stem)) return stem;
    static const QStringList wrappers { "env", "sh", "bash", "flatpak", "snap", "python3", "python", "java", "wine" };
    if (executable.isEmpty() || wrappers.contains(executable)) return {};
    QString id;
    for (const AppEntry &e : m_apps) {
        if (e.exec.section(QLatin1Char(' '), 0, 0).remove(QLatin1Char('"')).section(QLatin1Char('/'), -1) != executable) continue;
        if (!id.isEmpty()) return {};                         // kilka wpisów na jeden program – nie zgadujemy
        id = e.id;
    }
    return id;
}

QString AppModel::nameForAppId(const QString &appId) const
{
    const AppEntry *e = matchAppId(appId);
    if (e) return e->name;
    const QString name = hiddenEntry(appId).name;
    return name.isEmpty() ? appId : name;
}

QString AppModel::iconColor(const QString &iconName) const
{
    if (iconName.isEmpty())
        return {};
    auto it = m_iconColors.constFind(iconName);
    if (it != m_iconColors.constEnd())
        return *it;

    QIcon icon = QFileInfo(iconName).isAbsolute() ? QIcon(iconName) : QIcon::fromTheme(iconName);
    QString result;
    if (!icon.isNull()) {
        const QImage img = icon.pixmap(QSize(32, 32)).toImage().convertToFormat(QImage::Format_ARGB32);
        // Histogram odcieni (36 przedziałów) ważony nasyceniem i krycia – wybieramy najsilniejszy odcień.
        double weight[36] = {};
        double sumS[36] = {}, sumV[36] = {};
        double total = 0;
        for (int y = 0; y < img.height(); ++y) {
            const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                const QColor c = QColor::fromRgba(line[x]);
                const double a = c.alphaF();
                if (a < 0.5)
                    continue;
                total += a;
                const double sat = c.hsvSaturationF(), val = c.valueF();
                if (sat < 0.25 || val < 0.2 || c.hsvHue() < 0)
                    continue;
                const int bin = c.hsvHue() / 10;
                const double w = a * sat * (0.5 + val);
                weight[bin] += w;
                sumS[bin] += sat * w;
                sumV[bin] += val * w;
            }
        }
        int best = 0;
        double bestW = 0;
        for (int i = 0; i < 36; ++i) {
            const double w = weight[i] + 0.5 * (weight[(i + 35) % 36] + weight[(i + 1) % 36]);
            if (w > bestW) { bestW = w; best = i; }
        }
        // ikona musi być wyraźnie kolorowa, inaczej zostawiamy paletę
        if (total > 0 && weight[best] / total > 0.08) {
            const double sat = qBound(0.6, sumS[best] / weight[best] * 1.1, 0.88);
            const double val = qBound(0.48, sumV[best] / weight[best] * 0.8, 0.70);
            result = QColor::fromHsvF((best * 10 + 5) / 360.0, sat, val).name();
        }
    }
    m_iconColors.insert(iconName, result);
    return result;
}
