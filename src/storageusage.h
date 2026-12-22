#pragma once

#include <QObject>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>

// Zajętość dysków: wolne miejsce (bez podwójnego liczenia podwoluminów btrfs), co zajmuje miejsce w katalogu domowym
// i największe pozycje w wybranym katalogu. Liczy w tle rozmiar na dysku, twarde dowiązania raz, bez wchodzenia na inne dyski.
class StorageUsage : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY volumesChanged)         // { name, path, detail, total, free, home }
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)    // { id, name, path, size } – od największej
    Q_PROPERTY(bool scanning READ scanning NOTIFY categoriesChanged)
    Q_PROPERTY(double trash READ trash NOTIFY categoriesChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)                 // przeglądany katalog
    Q_PROPERTY(QVariantList items READ items NOTIFY folderChanged)              // { name, path, size, folder }
    Q_PROPERTY(bool browsing READ browsing NOTIFY folderChanged)                // liczenie trwa
    Q_PROPERTY(bool emptying READ emptying NOTIFY categoriesChanged)
public:
    using Stop = std::shared_ptr<std::atomic_bool>;
    struct Place { QString id, name, path; quint64 size = 0; };

    explicit StorageUsage(QObject *parent = nullptr);
    ~StorageUsage() override;

    QVariantList volumes() const { return m_volumes; }
    QVariantList categories() const { return m_categories; }
    bool scanning() const { return m_scanning; }
    double trash() const { return m_trash; }
    QString folder() const { return m_folder; }
    QVariantList items() const { return m_items; }
    bool browsing() const { return m_browsing; }
    bool emptying() const { return m_emptying; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void browse(const QString &path);
    Q_INVOKABLE void open(const QString &path);
    Q_INVOKABLE void emptyTrash();
    Q_INVOKABLE static QString sizeText(double bytes);

    // Miejsca (katalogi) z własnym licznikiem; pozostałe katalogi home: widoczne osobno, ukryte razem. step – po każdym katalogu
    static QList<Place> measureHome(const QString &home, QList<Place> places, const Stop &stop, const std::function<void(const QList<Place> &)> &step = {});
    static QVariantList measureFolder(const QString &path, const Stop &stop);
    static bool clearTrash(const QString &trash);       // zawartość Trash/files, info i expunged; false = coś zostało

signals:
    void volumesChanged();
    void categoriesChanged();
    void folderChanged();
    void trashEmptied(bool ok);

private:
    void publish(const QList<Place> &places, bool done);
    static QList<Place> knownPlaces();
    static QString trashPath();

    QVariantList m_volumes, m_categories, m_items;
    QString m_folder;
    double m_trash = 0;
    bool m_scanning = false, m_browsing = false, m_emptying = false;
    Stop m_scanStop, m_browseStop;
};
