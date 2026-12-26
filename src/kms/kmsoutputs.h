#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QMap>
#include <QObject>
#include <QTimer>

class QScreen;

// Rozdzielczość w trybie KMS – ten sam interfejs D-Bus co OutputControl (org.kafel.Output), więc strona
// Ustawienia → Wyświetlacz działa bez zmian. Tryb zmienia się od razu (Kms::setMode); bez potwierdzenia w 20 s wraca
// poprzedni, a do ustawień trafia dopiero potwierdzony. Od razu się nie da: ekran wyłączony i tryb programowy
// (linuxfb) – wtedy tryb jest tylko zapisywany i działa po zalogowaniu (Kms::prepare).
class KmsOutputs : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kafel.Output")
public:
    explicit KmsOutputs(QObject *parent = nullptr);
    bool start();
    void setLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror);      // zapisany układ (Qt ustawiło go przy starcie)
    // Zamknięta pokrywa z drugim monitorem: panel laptopa gaśnie, a gdy był głównym, zastępuje go monitor. Tylko do otwarcia –
    // układ z Ustawień zostaje bez zmian. Zmiana czeka, aż ekran świeci i nic innego się nie przestawia.
    void setPanelOff(bool off);

public slots:
    QString Describe() const;      // jak OutputControl + "applyOnLogin"
    bool SetMode(const QString &head, int width, int height, double hz, bool custom);    // odpowiedź, gdy karta przyjmie tryb
    // Układ: kolejność od lewej, ekran główny, wyłączone, kopie głównego. Od razu, z potwierdzeniem jak SetMode
    bool SetLayout(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror);
    void Confirm();
    void Revert();

signals:
    void modeConfirmed(const QString &head, int width, int height, double hz);
    void layoutConfirmed(const QStringList &order, const QString &primary, const QStringList &off, const QStringList &mirror);
    void screensChanged();         // lista wyłączonych albo kopii się zmieniła (Displays)
    void panelLeaving(const QString &name);     // tuż przed zgaszeniem panelu i tuż po powrocie (okna: ShellWindow)
    void panelBack(const QString &name);

private:
    struct Mode { int w = 0, h = 0; double hz = 0; };
    void check();                  // czy karta przyjęła tryb (pierwsza klatka idzie z wątku rysowania)
    void answer(bool ok);
    struct Layout { QStringList order; QString primary; QStringList off, mirror; };
    static Layout currentLayout();
    void apply(const Layout &l);   // l – układ z Ustawień; z zamkniętą pokrywą stosuje go bez panelu
    static Layout withoutPanel(Layout l);
    void switchPanel();
    void replugged(QScreen *screen);

    QString m_head;                // ekran w trakcie zmiany; "" = nic się nie dzieje
    Mode m_new;
    int m_previous = -1;           // tryb sprzed zmiany
    int m_checks = 0;
    QDBusMessage m_request;
    QTimer m_check, m_revert;
    bool m_layoutPending = false;  // czeka na potwierdzenie układ, nie tryb
    Layout m_layoutBefore, m_layout;
    bool m_panelWantedOff = false, m_panelOff = false;
    Layout m_beforeLid;            // gdy w Ustawieniach nie ma żadnego układu
    QTimer m_panel;
    QMap<QString, Mode> m_confirmed;   // potwierdzone w tej sesji (Qt pamięta konfigurację z logowania)
};
