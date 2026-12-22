#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class SystemConfig;

// Skróty klawiszowe: katalog działań Kafla z domyślnymi skrótami, zmiany użytkownika i jego własne skróty (program albo
// polecenie). Wspólne dla powłoki (KeyFilter) i Ustawień, więc obie strony tak samo nazywają kombinację: „Super+Ctrl+Left”.
// system.json: shortcuts { superStart, bindings: { działanie: [skróty] } (tylko zmienione), custom: [{ id, name, kind, target, combo }] }
class Shortcuts : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList actions READ actions NOTIFY changed)        // [{ id, label, group, combos, changed }]
    Q_PROPERTY(QVariantList custom READ custom NOTIFY changed)          // [{ id, name, kind: app | command, target, combo }]
    Q_PROPERTY(bool superStart READ superStart WRITE setSuperStart NOTIFY changed)      // samo Super otwiera Start
public:
    explicit Shortcuts(SystemConfig *config, QObject *parent = nullptr);

    QVariantList actions() const { return m_actions; }
    QVariantList custom() const { return m_custom; }
    bool superStart() const { return m_superStart; }
    void setSuperStart(bool on);
    QHash<QString, QString> bindings() const { return m_bindings; }     // skrót → działanie albo „custom:<id>”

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

signals:
    void changed();

private:
    void load();
    void write(QHash<QString, QStringList> combos, QVariantList custom);
    QHash<QString, QStringList> current() const;
    static QString syntaxProblem(const QString &combo);

    SystemConfig *m_config;
    QVariantList m_actions, m_custom;
    QHash<QString, QString> m_bindings;
    bool m_superStart = true;
};
