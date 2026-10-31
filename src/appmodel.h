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
    QString wmClass;     // StartupWMClass
    QStringList categories;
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
    // Lista wszystkich aplikacji (opcjonalnie przefiltrowana), posortowana po nazwie
    Q_INVOKABLE QVariantList list(const QString &query = QString()) const;
    // Ikona dla app_id okna Wayland (dopasowanie po id, StartupWMClass, Exec)
    Q_INVOKABLE QString iconForAppId(const QString &appId) const;
    Q_INVOKABLE QString nameForAppId(const QString &appId) const;
    // id pliku .desktop dla app_id okna Wayland ("" gdy nie pasuje żadna aplikacja)
    Q_INVOKABLE QString desktopIdForAppId(const QString &appId) const;
    // Kolor tła kafelka wyliczony z dominującego koloru ikony ("" dla ikon szarych/brakujących)
    Q_INVOKABLE QString iconColor(const QString &iconName) const;

    const AppEntry *find(const QString &id) const;

signals:
    void countChanged();

private:
    const AppEntry *matchAppId(const QString &appId) const;
    static QVariantMap toMap(const AppEntry &e);

    QList<AppEntry> m_apps;
    mutable QHash<QString, QString> m_iconColors;
};
