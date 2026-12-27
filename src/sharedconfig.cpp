#include "sharedconfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

const char *const kMarker = "/* kafel-theme */";      // nakładka Kafla w ~/.config/gtk-4.0/gtk.css
const char *const kGsettingsKeys[] = { "gtk-theme", "icon-theme", "color-scheme", "font-name", "document-font-name", "monospace-font-name", "cursor-theme", "cursor-size",
                                       "enable-animations", "org.gnome.desktop.a11y.interface high-contrast",
                                       "org.gnome.desktop.a11y.applications screen-reader-enabled" };     // bez schematu: org.gnome.desktop.interface
QStringList gsArgs(const QString &command, const QString &key)
{
    const qsizetype space = key.indexOf(QLatin1Char(' '));
    return { command, space < 0 ? QStringLiteral("org.gnome.desktop.interface") : key.left(space), key.mid(space + 1) };
}
struct KdeKey { const char *file, *group, *key; };
const KdeKey kKdeKeys[] = { { "kdeglobals", "General", "font" }, { "kdeglobals", "General", "menuFont" }, { "kdeglobals", "General", "toolBarFont" }, { "kdeglobals", "General", "fixed" },
                            { "kcminputrc", "Mouse", "cursorTheme" }, { "kcminputrc", "Mouse", "cursorSize" },
                            { "kdeglobals", "KDE", "AnimationDurationFactor" } };
QString kdeId(const QString &file, const QString &group, const QString &key) { return file + QLatin1Char('|') + group + QLatin1Char('|') + key; }

QString configDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation); }

QStringList sharedFiles()
{
    const QString c = configDir();
    return { c + QStringLiteral("/gtk-3.0/settings.ini"), c + QStringLiteral("/gtk-4.0/settings.ini"),
             c + QStringLiteral("/gtk-4.0/gtk.css") };
}

QString run(const QString &program, const QStringList &args, bool *ok = nullptr, int timeoutMs = 5000)
{
    if (ok) *ok = false;
    if (QStandardPaths::findExecutable(program).isEmpty()) return {};
    QProcess p;
    // narzędzia (plasma-apply-colorscheme to program Qt) nie potrzebują ekranu – bez tego po końcu sesji
    // (brak gniazda Wayland) kończą się błędem, a w sesji łączyłyby się z hostem zamiast z Kaflem
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    p.setProcessEnvironment(env);
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (program != QLatin1String("gsettings") || args.value(0) != QLatin1String("get"))
            qWarning("kafel: wspólny wygląd: %s %s – błąd: %s", qPrintable(program), qPrintable(args.join(QLatin1Char(' '))),
                     qPrintable(QString::fromUtf8(p.readAllStandardError()).trimmed().left(300)));
        return {};
    }
    if (ok) *ok = true;
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

bool writeText(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(text.toUtf8());
    return f.commit();
}

// Motyw GTK do przywrócenia zamiast „Kafel”, który przeciekł z wcześniejszych wersji Kafla (bez migawek)
QString fallbackGtkTheme()
{
    for (const QString &root : { QStringLiteral("/usr/share/themes"), QStringLiteral("/usr/local/share/themes") })
        if (QFileInfo::exists(root + QStringLiteral("/Breeze/gtk-3.0"))) return QStringLiteral("Breeze");
    return QStringLiteral("Adwaita");
}

QString kdeglobals() { return configDir() + QStringLiteral("/kdeglobals"); }

} // namespace

namespace SharedConfig {

QString snapshotPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/kafel/shared-appearance.json");
}

bool active() { return QFile::exists(snapshotPath()); }

bool begin()
{
    if (active()) {
        qInfo("kafel: wspólny wygląd: migawka z poprzedniej sesji zostaje (zostanie przywrócona przy wylogowaniu)");
        return false;
    }
    QJsonObject gs, files, kde;
    const QString fallback = fallbackGtkTheme();
    for (const char *key : kGsettingsKeys) {
        bool ok = false;
        QString v = run(QStringLiteral("gsettings"), gsArgs(QStringLiteral("get"), QLatin1String(key)), &ok);
        if (!ok) continue;
        if (qstrcmp(key, "gtk-theme") == 0 && v == QLatin1String("'Kafel'"))
            v = QLatin1Char('\'') + fallback + QLatin1Char('\'');
        gs.insert(QLatin1String(key), v);
    }
    for (const QString &path : sharedFiles()) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) { files.insert(path, QJsonValue::Null); continue; }
        QString text = QString::fromUtf8(f.readAll());
        if (path.endsWith(QLatin1String(".css")) && text.contains(QLatin1String(kMarker))) {
            files.insert(path, QJsonValue::Null);          // nakładka Kafla – przed Kaflem pliku nie było
            continue;
        }
        if (path.endsWith(QLatin1String(".ini")))
            text.replace(QStringLiteral("gtk-theme-name=Kafel\n"), QStringLiteral("gtk-theme-name=") + fallback + QLatin1Char('\n'));
        files.insert(path, text);
    }
    if (QFile::exists(kdeglobals())) {
        const QString scheme = iniGet(kdeglobals(), QStringLiteral("General"), QStringLiteral("ColorScheme"));
        const QString icons = iniGet(kdeglobals(), QStringLiteral("Icons"), QStringLiteral("Theme"));
        kde.insert(QStringLiteral("colorScheme"), scheme);
        kde.insert(QStringLiteral("iconTheme"), icons.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(icons));
    }
    QJsonObject keys;
    for (const KdeKey &k : kKdeKeys) {
        const QString v = iniGet(configDir() + QLatin1Char('/') + QLatin1String(k.file), QLatin1String(k.group), QLatin1String(k.key));
        keys.insert(kdeId(QLatin1String(k.file), QLatin1String(k.group), QLatin1String(k.key)), v.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(v));
    }
    const QJsonObject root { { QStringLiteral("keys"), keys }, { QStringLiteral("gsettings"), gs }, { QStringLiteral("files"), files }, { QStringLiteral("kde"), kde } };
    if (!writeText(snapshotPath(), QString::fromUtf8(QJsonDocument(root).toJson()))) {
        qWarning("kafel: wspólny wygląd: nie udało się zapisać migawki %s", qPrintable(snapshotPath()));
        return false;
    }
    qInfo("kafel: wspólny wygląd: zapisano migawkę (przywrócona przy wylogowaniu)");
    return true;
}

bool restore()
{
    QFile f(snapshotPath());
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    f.close();

    const QJsonObject files = root.value(QStringLiteral("files")).toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (it.value().isNull()) {
            // plik Kafla (np. nakładka gtk.css) – usuwamy tylko własny, nigdy cudzy
            QFile cur(it.key());
            if (cur.open(QIODevice::ReadOnly) && (!it.key().endsWith(QLatin1String(".css")) || cur.readAll().contains(kMarker)))
                QFile::remove(it.key());
        } else {
            writeText(it.key(), it.value().toString());
        }
    }
    const QJsonObject gs = root.value(QStringLiteral("gsettings")).toObject();
    for (auto it = gs.begin(); it != gs.end(); ++it)
        run(QStringLiteral("gsettings"), gsArgs(QStringLiteral("set"), it.key()) << it.value().toString());

    const QJsonObject kde = root.value(QStringLiteral("kde")).toObject();
    if (!kde.isEmpty()) {
        const QString scheme = kde.value(QStringLiteral("colorScheme")).toString();
        if (!scheme.isEmpty() && scheme != iniGet(kdeglobals(), QStringLiteral("General"), QStringLiteral("ColorScheme")))
            run(QStringLiteral("plasma-apply-colorscheme"), { scheme }, nullptr, 20000);   // pierwsze uruchomienie aktywuje portal – bywa wolne
        const QString kw = QStandardPaths::findExecutable(QStringLiteral("kwriteconfig6"));
        if (!kw.isEmpty()) {
            const QJsonValue icons = kde.value(QStringLiteral("iconTheme"));
            QStringList args { QStringLiteral("--file"), kdeglobals(), QStringLiteral("--group"), QStringLiteral("Icons"),
                               QStringLiteral("--key"), QStringLiteral("Theme") };
            if (icons.isNull()) args << QStringLiteral("--delete");
            else args << icons.toString();
            run(kw, args);
        }
    }
    const QJsonObject keys = root.value(QStringLiteral("keys")).toObject();
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        const QStringList id = it.key().split(QLatin1Char('|'));
        const QString path = configDir() + QLatin1Char('/') + id.value(0);
        if (it.value().isNull()) iniRemove(path, id.value(1), id.value(2));
        else iniSet(path, id.value(1), id.value(2), it.value().toString());
    }
    QFile::remove(snapshotPath());
    qInfo("kafel: wspólny wygląd: przywrócono ustawienia sprzed sesji Kafla");
    return true;
}

// ---------- INI z zachowaniem układu pliku ----------
static bool isGroupLine(const QString &t) { return t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']')); }

QString iniGet(const QString &path, const QString &group, const QString &key)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    bool in = false;
    for (const QString &line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (isGroupLine(t)) { in = t.mid(1, t.size() - 2) == group; continue; }
        if (!in) continue;
        const int eq = t.indexOf(QLatin1Char('='));
        if (eq > 0 && t.left(eq).trimmed() == key) return t.mid(eq + 1).trimmed();
    }
    return {};
}

bool iniSet(const QString &path, const QString &group, const QString &key, const QString &value)
{
    QStringList lines;
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    }
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    const QString entry = key + QLatin1Char('=') + value;
    int groupStart = -1, lastInGroup = -1;
    bool in = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (isGroupLine(t)) {
            in = t.mid(1, t.size() - 2) == group;
            if (in && groupStart < 0) { groupStart = i; lastInGroup = i; }
            continue;
        }
        if (!in) continue;
        if (!t.isEmpty()) lastInGroup = i;
        const int eq = t.indexOf(QLatin1Char('='));
        if (eq > 0 && t.left(eq).trimmed() == key) {
            if (lines.at(i) == entry) return true;       // bez zmian – nie dotykamy pliku
            lines[i] = entry;
            return writeText(path, lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        }
    }
    if (groupStart < 0) {
        if (!lines.isEmpty() && !lines.last().trimmed().isEmpty()) lines << QString();
        lines << QLatin1Char('[') + group + QLatin1Char(']') << entry;
    } else {
        lines.insert(lastInGroup + 1, entry);
    }
    return writeText(path, lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}

bool iniRemove(const QString &path, const QString &group, const QString &key)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return true;
    QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    f.close();
    bool in = false, changed = false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (isGroupLine(t)) { in = t.mid(1, t.size() - 2) == group; continue; }
        const qsizetype eq = t.indexOf(QLatin1Char('='));
        if (in && eq > 0 && t.left(eq).trimmed() == key) { lines.removeAt(i--); changed = true; }
    }
    if (!changed) return true;
    const QString text = lines.join(QLatin1Char('\n'));
    // plik, w którym został tylko nasz pusty nagłówek, założył Kafel
    if (text.trimmed() == QLatin1Char('[') + group + QLatin1Char(']')) return QFile::remove(path);
    return writeText(path, text);
}

void revert(const QStringList &gsettings, const QString &kdeFile, const QString &kdeGroup, const QStringList &kdeKeys, const QStringList &gtkKeys)
{
    QFile f(snapshotPath());
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object(), keys = root.value(QStringLiteral("keys")).toObject(),
                      gs = root.value(QStringLiteral("gsettings")).toObject(), files = root.value(QStringLiteral("files")).toObject();
    const auto before = [&](const QString &key) { return keys.value(kdeId(QFileInfo(kdeFile).fileName(), kdeGroup, key)); };
    if (!kdeKeys.isEmpty() && (keys.isEmpty() || iniGet(kdeFile, kdeGroup, kdeKeys.value(0)) == before(kdeKeys.value(0)).toString())) return;
    for (const QString &k : kdeKeys) {
        if (before(k).isString()) iniSet(kdeFile, kdeGroup, k, before(k).toString());
        else iniRemove(kdeFile, kdeGroup, k);
    }
    for (const QString &k : gsettings)
        if (gs.contains(k)) run(QStringLiteral("gsettings"), gsArgs(QStringLiteral("set"), k) << gs.value(k).toString());
    const QString group = QStringLiteral("Settings");
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (!it.key().endsWith(QLatin1String(".ini"))) continue;
        for (const QString &k : gtkKeys) {
            QString old;
            for (const QString &l : it.value().toString().split(QLatin1Char('\n'))) if (l.section(QLatin1Char('='), 0, 0).trimmed() == k) old = l.section(QLatin1Char('='), 1).trimmed();
            if (old.isEmpty()) iniRemove(it.key(), group, k);
            else iniSet(it.key(), group, k, old);
        }
    }
}

} // namespace SharedConfig
