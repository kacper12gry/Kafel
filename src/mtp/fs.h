#pragma once

#include "ptp.h"

#include <deque>
#include <memory>
#include <unordered_map>

struct fuse_entry_out;
struct fuse_attr;

// Pliki telefonu albo aparatu jako system plików FUSE (protokół jądra wprost, bez libfuse).
//  * Lista katalogu jest pamiętana krótko; zdarzenia urządzenia (nowe zdjęcie) unieważniają ją od razu.
//  * MTP nie umie dopisać do pliku: zapis zbiera się w pliku tymczasowym na dysku i idzie do urządzenia przy close(),
//    więc błąd (brak miejsca) dostaje program, który zapisuje. Zastępowany plik znika dopiero po przesłaniu nowego.
//  * Dwa atrybuty dla Plików: „user.kafel.thumbnail” – miniatura przygotowana przez urządzenie (JPEG, bez pobierania zdjęcia),
//    „user.kafel.sent” – ile bajtów zapisywanego pliku już poszło do urządzenia (dostępny także w trakcie close()).
//  * Gdy trwa przesyłanie, na pytania o znane już katalogi odpowiadamy z pamięci – reszta czeka.
class MtpFs
{
public:
    struct Progress { std::string name; uint64_t done = 0, total = 0; };       // pusta nazwa: nic się nie przesyła
    MtpFs(ptp::Session &s, int fuse, std::vector<ptp::Storage> storages, std::string spoolDir);
    ~MtpFs();

    bool serve();                   // jedno żądanie jądra; false = odmontowany
    void event(const Bytes &e);     // zdarzenie urządzenia
    std::function<void(const Progress &)> onProgress;

private:
    struct Spool { int fd = -1; uint64_t size = 0; bool dirty = false; int users = 0; ~Spool(); };
    struct Node {
        uint64_t id = 0, lookups = 0;
        Node *parent = nullptr;
        ptp::Object object;                         // handle 0: katalog główny, magazyn albo plik jeszcze nieprzesłany
        bool dir = false, gone = false;
        std::unordered_map<std::string, Node *> children;
        std::vector<Node *> order;                  // kolejność dla readdir
        double listed = -1, cost = 0;               // kiedy i jak długo czytano listę; -1 = trzeba przeczytać
        std::unique_ptr<Spool> spool;
    };
    struct Handle { Node *node = nullptr; bool write = false; uint64_t at = 0, next = 0; Bytes data; std::vector<Node *> entries; uint32_t chunk = 0; };
    struct Later {};                                // potrzebne urządzenie, a trwa przesyłanie

    void handle(const Bytes &request);
    void reply(uint64_t unique, int error, const void *data = nullptr, size_t size = 0);
    Node *node(uint64_t id) const;
    Node *add(Node *parent, const ptp::Object &o);
    void remove(Node *n);
    void forget(uint64_t id, uint64_t count);
    int refresh(Node *dir, bool force = false);
    Node *child(Node *dir, const std::string &name, int *error);
    void attributes(const Node *n, fuse_attr *a) const;
    void entry(Node *n, fuse_entry_out *e);
    int spool(Node *n, bool keep);                  // keep: z dotychczasową treścią
    int upload(Node *n);
    int settle(Node *n);                            // plik czekający na przesłanie – teraz
    int drop(Node *n);
    int move(Node *n, Node *to, const std::string &name, bool replace);
    int read(Handle &h, uint64_t offset, uint32_t size, const uint8_t **data, size_t *got);
    int writableHere(const Node *dir) const;
    static int error(const ptp::Reply &r);
    void need() const { if (m_sending) throw Later(); }

    ptp::Session &m_dev;
    int m_fuse;
    std::vector<ptp::Storage> m_storages;
    std::string m_spoolDir;
    std::unordered_map<uint64_t, std::unique_ptr<Node>> m_nodes;
    std::unordered_map<uint32_t, Node *> m_byHandle;
    std::unordered_map<uint64_t, std::unique_ptr<Handle>> m_handles;
    std::deque<Bytes> m_waiting;
    Bytes m_request;
    uint64_t m_lastNode = 1, m_lastHandle = 0;
    double m_spaceAt = -1;
    const Node *m_sentNode = nullptr;               // tylko podczas przesyłania
    uint64_t m_sent = 0;
    bool m_sending = false, m_done = false;
};
