#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QStringList>
#include <QVariantMap>

// Lista zainstalowanych aplikacji (pliki .desktop z XDG_DATA_DIRS).
struct AppEntry {
    QString id;          // np. "org.kde.dolphin" (nazwa pliku bez .desktop)
    QString name;
    QString genericName;
    QString comment;
    QString icon;
    QString exec;
    QString file;        // plik .desktop
    QString wmClass;     // StartupWMClass
    QStringList categories;
    QStringList keywords;  // Keywords (zlokalizowane) – do wyszukiwania
    bool terminal = false;
};

class AppModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles { IdRole = Qt::UserRole + 1, NameRole, GenericNameRole, CommentRole,
                 IconRole, CategoriesRole, LetterRole };

    explicit AppModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return m_apps.size(); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantMap get(const QString &id) const;
    Q_INVOKABLE bool contains(const QString &id) const;
    // Bez zapytania: wszystkie aplikacje po nazwie. Z zapytaniem: dopasowane, od najlepszych (początek nazwy,
    // początek słowa, reszta nazwy, nazwa ogólna i słowa kluczowe, opis), bez względu na wielkość liter i polskie
    // znaki („lacz” = „łącz”); usage {appId: liczba uruchomień} rozstrzyga remisy. Wynik ma matchStart/matchLength
    // (dopasowanie w nazwie, -1 = gdzie indziej) do wyróżnienia.
    Q_INVOKABLE QVariantList list(const QString &query = QString(), const QVariantMap &usage = {}) const;
    // Zapis do wyszukiwania: małe litery, bez znaków diakrytycznych (długość bez zmian – indeksy pasują do oryginału)
    static QString fold(const QString &s);
    // Ikona dla app_id okna Wayland (dopasowanie po id, StartupWMClass, Exec)
    Q_INVOKABLE QString iconForAppId(const QString &appId) const;
    Q_INVOKABLE QString nameForAppId(const QString &appId) const;
    // id pliku .desktop dla app_id okna Wayland ("" gdy nie pasuje żadna aplikacja)
    Q_INVOKABLE QString desktopIdForAppId(const QString &appId) const;
    // Kolor tła kafelka wyliczony z dominującego koloru ikony ("" dla ikon szarych/brakujących)
    Q_INVOKABLE QString iconColor(const QString &iconName) const;

    const AppEntry *find(const QString &id) const;
    // Program z menu, do którego należy wpis autostartu: ta sama nazwa pliku albo ten sam plik wykonywalny; "" = żaden
    QString idForAutostart(const QString &file, const QString &executable) const;

signals:
    void countChanged();

private:
    AppEntry hiddenEntry(const QString &appId) const;
    mutable QHash<QString, AppEntry> m_hidden;
    const AppEntry *matchAppId(const QString &appId) const;
    static QVariantMap toMap(const AppEntry &e);

    QList<AppEntry> m_apps;
    mutable QHash<QString, QString> m_iconColors;
};
