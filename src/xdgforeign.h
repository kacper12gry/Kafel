#pragma once

#include <QHash>
#include <QPointer>
#include <QtWaylandCompositor/QWaylandCompositorExtensionTemplate>
#include <QtWaylandCompositor/QWaylandSurface>

#include <memory>

#include "qwayland-server-xdg-foreign-unstable-v2.h"

// Zaimportowane okno (zxdg_imported_v1 albo v2): program, który je ma, może ustawiać je jako rodzica swoich okien
class ForeignImport
{
public:
    virtual ~ForeignImport() = default;
    virtual void sendGone() = 0;                   // zdarzenie „destroyed”: okna już nie ma
    QString handle;
};

// Serwer xdg_foreign (v1 dla GTK 3, v2 dla GTK 4 i KDE): okno jednego programu jako rodzic okna innego. Program oddaje
// portalowi uchwyt swojego okna (parent_window „wayland:…”), a portal przypina do niego okno wyboru pliku, zgody albo
// druku. Uchwyt jest losowy – zna go tylko ten, komu program go podał. Uchwyty obu wersji są wspólne.
// Powłoka pyta o rodzica przez parentOf (WindowChrome.parentChrome); rodzic z xdg_toplevel.set_parent ma pierwszeństwo.
class XdgForeign : public QWaylandCompositorExtensionTemplate<XdgForeign>
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)          // rośnie przy każdej zmianie powiązań
public:
    explicit XdgForeign(QWaylandObject *container = nullptr);
    ~XdgForeign() override;
    void initialize() override;
    static const struct wl_interface *interface() { return QtWaylandServer::zxdg_exporter_v2::interface(); }
    static QByteArray interfaceName() { return QtWaylandServer::zxdg_exporter_v2::interfaceName(); }

    int revision() const { return m_revision; }
    Q_INVOKABLE QWaylandSurface *parentOf(QWaylandSurface *surface) const;

    QString exportSurface(QWaylandSurface *surface);
    void revoke(const QString &handle);            // koniec udostępniania albo okna
    void addImport(ForeignImport *import);         // nieznany uchwyt: od razu sendGone
    void removeImport(ForeignImport *import);
    void setParent(ForeignImport *import, QWaylandSurface *child);

signals:
    void changed();

private:
    void unlink(ForeignImport *import);
    void touch() { ++m_revision; emit changed(); }

    struct Link { QPointer<QWaylandSurface> parent; ForeignImport *by = nullptr; };
    QHash<QString, QPointer<QWaylandSurface>> m_exports;
    QList<ForeignImport *> m_imports;
    QHash<QWaylandSurface *, Link> m_links;        // okno → rodzic
    int m_revision = 0;
    struct Globals;
    std::unique_ptr<Globals> m_globals;
};
