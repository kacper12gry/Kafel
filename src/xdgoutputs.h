#pragma once

#include <QHash>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QSize>
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandXdgOutputManagerV1>
#include <QtWaylandCompositor/private/qwaylandoutput_p.h>

#include "globalversion.h"

// Logiczna geometria jednego ekranu (zxdg_output_v1) tworzona jawnie z wyjściem i menedżerem. XdgOutputV1 z QML
// szuka menedżera w rozszerzeniach kompozytora w chwili utworzenia – za wcześnie (rozszerzenia rejestruje dopiero
// gotowy kompozytor), a ekrany z Instantiator nie mają kompozytora wśród rodziców. Niezarejestrowane wyjście =
// błąd protokołu u programu (Qt 6.8 zrywa połączenie), więc tworzymy je tu, gdy oba są już znane.
class KafelXdgOutput : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QWaylandOutput *output READ output WRITE setOutput NOTIFY changed)
    Q_PROPERTY(QWaylandXdgOutputManagerV1 *manager READ manager WRITE setManager NOTIFY changed)
    Q_PROPERTY(QString name MEMBER m_name WRITE setName NOTIFY changed)
    Q_PROPERTY(QString description MEMBER m_description WRITE setDescription NOTIFY changed)
    Q_PROPERTY(QPoint logicalPosition MEMBER m_position WRITE setLogicalPosition NOTIFY changed)
    Q_PROPERTY(QSize logicalSize MEMBER m_size WRITE setLogicalSize NOTIFY changed)
public:
    explicit KafelXdgOutput(QObject *parent = nullptr) : QObject(parent) {}
    ~KafelXdgOutput() override { if (m_output) names().remove(m_output.data()); delete m_xdg; }
    // nazwa wyjścia widziana przez programy (wl_output/xdg_output) – zrzuty ekranu po nazwie (Spectacle)
    static QString nameFor(const QObject *output) { return names().value(output); }

    QWaylandOutput *output() const { return m_output; }
    QWaylandXdgOutputManagerV1 *manager() const { return m_manager; }
    void setOutput(QWaylandOutput *o) { m_output = o; sync(); }
    void setManager(QWaylandXdgOutputManagerV1 *m)
    {
        if (m == m_manager) return;
        if (m_manager) disconnect(m_manager, nullptr, this, nullptr);
        delete m_xdg;
        m_manager = m;
        // Przy zamykaniu Kafla menedżer znika przed ekranami, a QWaylandXdgOutputV1 wyrejestrowuje się z niego
        // w destruktorze przez zwykły wskaźnik – usuwamy je, póki dane menedżera jeszcze istnieją
        if (m) connect(m, &QObject::destroyed, this, [this] { delete m_xdg; });
        sync();
    }
    void setName(const QString &n) { m_name = n; sync(); }
    void setDescription(const QString &d) { m_description = d; sync(); }
    void setLogicalPosition(const QPoint &p) { m_position = p; sync(); }
    void setLogicalSize(const QSize &s) { m_size = s; sync(); }

signals:
    void changed();

private:
    static QHash<const QObject *, QString> &names() { static QHash<const QObject *, QString> n; return n; }
    void sync()
    {
        if (!m_xdg && m_output && m_manager) m_xdg = new QWaylandXdgOutputV1(m_output, m_manager);
        if (m_xdg) {
            if (!m_name.isEmpty() && m_xdg->name() != m_name) {
                m_xdg->setName(m_name);
                names().insert(m_output.data(), m_name);
                // ta sama nazwa w wl_output (QScreen::name() w programach)
                kafelSetOutputName(static_cast<QtWaylandServer::wl_output *>(QWaylandOutputPrivate::get(m_output)), m_name.toUtf8());
            }
            m_xdg->setDescription(m_description);
            m_xdg->setLogicalPosition(m_position);
            if (!m_size.isEmpty()) m_xdg->setLogicalSize(m_size);
        }
        emit changed();
    }
    QPointer<QWaylandOutput> m_output;
    QPointer<QWaylandXdgOutputManagerV1> m_manager;
    QPointer<QWaylandXdgOutputV1> m_xdg;
    QString m_name, m_description;
    QPoint m_position;
    QSize m_size;
};
