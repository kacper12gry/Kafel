#pragma once

#include <QDateTime>
#include <QMutex>
#include <QPointer>
#include <QThread>
#include <QObject>
#include <QVariant>
#include <QVector>

// Wyszukiwanie na ekranie Start poza aplikacjami (te ma AppModel):
//  - kalkulator: własny parser wyrażeń (bez eval) – + − × ÷ ^ %, nawiasy, przecinek dziesiętny, pi, e, sqrt, sin…
//  - ustawienia: pojedyncze opcje i strony aplikacji Ustawienia (otwierane na właściwej stronie),
//  - pliki: indeks nazw plików z katalogu domowego budowany w tle (bez inotify – odświeżany przy otwarciu Startu,
//    gdy jest starszy niż kilka minut), z premią dla ostatnio używanych (recently-used.xbel),
//  - polecenie: pierwsze słowo to program z PATH.
class Search : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool indexing READ indexing NOTIFY indexChanged)
    Q_PROPERTY(int fileCount READ fileCount NOTIFY indexChanged)
public:
    explicit Search(QObject *parent = nullptr);
    ~Search() override;

    // { ok, value, text } – text sformatowany po polsku (przecinek), ok=false gdy to nie wyrażenie
    Q_INVOKABLE static QVariantMap calculate(const QString &expression);
    // [{ title, detail, page, icon }]
    Q_INVOKABLE static QVariantList settings(const QString &query, int limit = 4);
    // [{ name, path, dir, icon }]
    Q_INVOKABLE QVariantList files(const QString &query, int limit = 8) const;
    // ścieżka programu, gdy pierwsze słowo zapytania to program z PATH; "" w przeciwnym razie
    Q_INVOKABLE static QString command(const QString &query);
    // Podział wiersza polecenia jak w powłoce: 'apostrofy' (dosłownie), "cudzysłowy" (\" \\ \$ \` w środku),
    // \ przed znakiem poza cudzysłowami. Bez rozwijania zmiennych – to robi sh -c. Niedomknięty cudzysłów: pusta lista.
    static QStringList splitWords(const QString &commandLine);
    // przebuduj indeks plików, jeśli jest starszy niż maxAgeSec (0 = zawsze)
    Q_INVOKABLE void refreshFiles(int maxAgeSec = 300);

    bool indexing() const { return m_thread != nullptr; }
    int fileCount() const;

    // dla testów: katalog główny indeksu (domyślnie katalog domowy)
    void setRoot(const QString &root) { m_root = root; }
    struct FileEntry { QString name, folded, path; qint64 recent = 0; };
    static QVector<FileEntry> scan(const QString &root, int maxFiles);

signals:
    void indexChanged();

private:
    QString m_root;
    mutable QMutex m_mutex;
    QVector<FileEntry> m_files;
    QDateTime m_builtAt;
    QPointer<QThread> m_thread;           // budowanie indeksu w tle
    QVector<FileEntry> m_pending;
};
