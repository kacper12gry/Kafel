#pragma once

// Polecenia: podział na słowa jak w powłoce i pole Exec z plików .desktop (menu, autostart, uprawnienia do zrzutów).

#include <QFile>
#include <QProcess>
#include <QString>
#include <QStringList>

namespace CommandLine {

// 'apostrofy' (dosłownie), "cudzysłowy" (\" \\ \$ \` w środku), \ przed znakiem poza cudzysłowami. Bez rozwijania zmiennych –
// to robi sh -c. Niedomknięty cudzysłów: pusta lista.
inline QStringList words(const QString &line)
{
    QStringList out;
    QString word;
    bool inWord = false;
    enum { None, Single, Double } quote = None;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (quote == Single) {
            if (c == QLatin1Char('\'')) quote = None;
            else word += c;
        } else if (quote == Double) {
            if (c == QLatin1Char('"')) quote = None;
            else if (c == QLatin1Char('\\') && i + 1 < line.size() && QStringLiteral("\"\\$`").contains(line.at(i + 1))) word += line.at(++i);
            else word += c;
        } else if (c.isSpace()) {
            if (inWord) { out << word; word.clear(); inWord = false; }
        } else {
            inWord = true;
            if (c == QLatin1Char('\'')) quote = Single;
            else if (c == QLatin1Char('"')) quote = Double;
            else if (c == QLatin1Char('\\') && i + 1 < line.size()) word += line.at(++i);
            else word += c;
        }
    }
    if (quote != None) return {};
    if (inWord) out << word;
    return out;
}

// Znaki specjalne w wartościach plików .desktop: \s \n \t \r \\ (skróty Wine mają przez to po cztery ukośniki)
inline QString unescape(const QString &value)
{
    QString out;
    for (int i = 0; i < value.size(); ++i) {
        const int at = value.at(i) == QLatin1Char('\\') && i + 1 < value.size() ? QStringLiteral("sntr\\").indexOf(value.at(i + 1)) : -1;
        if (at < 0) { out += value.at(i); continue; }
        out += QLatin1Char(" \n\t\r\\"[at]);
        ++i;
    }
    return out;
}

// Exec → program i argumenty. Uruchamiamy bez plików, więc %f %F %u %U znikają; %c to nazwa, %i ikona, %k plik .desktop.
inline QStringList fromExec(const QString &exec, const QString &name = {}, const QString &icon = {}, const QString &file = {})
{
    QStringList parts = words(unescape(exec)), out;
    if (parts.isEmpty()) parts = QProcess::splitCommand(exec);      // zapis niezgodny ze specyfikacją (samotny apostrof w ścieżce)
    for (const QString &p : std::as_const(parts)) {
        if (p == QLatin1String("%i")) { if (!icon.isEmpty()) out << QStringLiteral("--icon") << icon; continue; }
        QString s;
        bool dropped = false;
        for (int i = 0; i < p.size(); ++i) {
            const QChar code = p.at(i) == QLatin1Char('%') && i + 1 < p.size() ? p.at(i + 1) : QChar();
            if (code == QLatin1Char('%')) s += code;
            else if (code == QLatin1Char('c')) s += name;
            else if (code == QLatin1Char('k')) s += file;
            else if (!code.isNull() && QStringLiteral("fFuUdDnNvmi").contains(code)) dropped = true;
            else { s += p.at(i); continue; }
            ++i;
        }
        if (!s.isEmpty() || !dropped) out << s;
    }
    return out;
}

// Program działającego procesu. Po aktualizacji jądro dopisuje do ścieżki „ (deleted)” – to dalej ten sam program.
inline QString programPath(qint64 pid)
{
    QString path = QFile::symLinkTarget(QStringLiteral("/proc/%1/exe").arg(pid));
    if (path.endsWith(QLatin1String(" (deleted)")) && !QFile::exists(path)) path.chop(10);
    return path;
}

inline QString programName(qint64 pid) { return programPath(pid).section(QLatin1Char('/'), -1); }

}
