#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class SystemConfig;

// Skróty klawiszowe: katalog działań Kafla z domyślnymi skrótami, zmiany użytkownika i jego własne skróty (program albo
// polecenie). Wspólne dla powłoki (KeyFilter) i Ustawień, więc obie strony tak samo nazywają kombinację: „Super+Ctrl+Left”.
// Osobno: skróty, o które poprosiły programy (portal GlobalShortcuts, src/portal/globalshortcutsportal.*).
// system.json: shortcuts { superStart, bindings: { działanie: [skróty] } (tylko zmienione), custom: [{ id, name, kind, target, combo }],
//                           programs: [{ app, id, description, combo }] }
class Shortcuts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList actions READ actions NOTIFY changed)        // [{ id, label, group, combos, changed }]
    Q_PROPERTY(QVariantList custom READ custom NOTIFY changed)          // [{ id, name, kind: app | command, target, combo }]
    Q_PROPERTY(QVariantList programs READ programs NOTIFY changed)      // [{ app (app_id), id, description, combo, key }]
    Q_PROPERTY(bool superStart READ superStart WRITE setSuperStart NOTIFY changed)      // samo Super otwiera Start
public:
    explicit Shortcuts(SystemConfig *config, QObject *parent = nullptr);

    QVariantList actions() const { return m_actions; }
    QVariantList custom() const { return m_custom; }
    QVariantList programs() const { return m_programs; }
    bool superStart() const { return m_superStart; }
    void setSuperStart(bool on);
    QHash<QString, QString> bindings() const { return m_bindings; }     // skrót → działanie, „custom:<id>” albo programAction()

    // Nazwa kombinacji ze zdarzenia klawiatury; pusta: sam modyfikator, nieznany klawisz albo AltGr (pisze znaki).
    // scan (evdev + 8) daje klawisz bez względu na Shift i układ: Super+Shift+1 to nie „!”, a cyrylica ma litery z US.
    Q_INVOKABLE static QString combo(int key, int modifiers, quint32 scan);
    Q_INVOKABLE static QStringList keys(const QString &combo);          // napisy na klawiszach: ["Super", "←"]
    Q_INVOKABLE QString problem(const QString &combo) const;            // dlaczego nie można; "" = można
    Q_INVOKABLE static QString warning(const QString &combo);           // można, ale odbierze klawisze programom
    Q_INVOKABLE QString owner(const QString &combo, const QString &except) const;       // kto dziś ma ten skrót ("" = nikt)

    // Nowy właściciel zabiera skrót poprzedniemu
    Q_INVOKABLE void setAction(const QString &id, const QStringList &combos);
    Q_INVOKABLE void resetAction(const QString &id);
    Q_INVOKABLE void resetAll();                                        // własne skróty użytkownika zostają
    Q_INVOKABLE void saveCustom(const QVariantMap &entry);              // bez id – nowy
    Q_INVOKABLE void removeCustom(const QString &id);
    QVariantMap customEntry(const QString &id) const;

    static QString programAction(const QString &app, const QString &id) { return QStringLiteral("program:") + app + QLatin1Char('\n') + id; }
    // Propozycja programu („CTRL+ALT+k”, XDG shortcuts) po naszemu; "" = nieznany zapis
    static QString fromTrigger(const QString &trigger);
    QVariantList programEntries(const QString &app) const;
    void savePrograms(const QString &app, const QVariantList &entries);     // [{ id, description, combo }]; pozostałe skróty programu zostają
    Q_INVOKABLE void setProgram(const QString &app, const QString &id, const QString &combo);
    Q_INVOKABLE void removeProgram(const QString &app, const QString &id);

signals:
    void changed();

private:
    void load();
    void write(QHash<QString, QStringList> combos, QVariantList custom, QVariantList programs);
    QHash<QString, QStringList> current() const;
    static QString syntaxProblem(const QString &combo);

    SystemConfig *m_config;
    QVariantList m_actions, m_custom, m_programs;
    QHash<QString, QString> m_bindings;
    bool m_superStart = true;
};
