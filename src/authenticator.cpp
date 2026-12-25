#include "authenticator.h"
#include "distro.h"

#include <QFile>
#include <QLibrary>
#include <QThread>

#include <cstdlib>
#include <cstring>
#include <pwd.h>
#include <unistd.h>

// Minimalne deklaracje PAM (ABI stabilne od lat) – zamiast <security/pam_appl.h>
namespace {
struct PamMessage { int msg_style; const char *msg; };
struct PamResponse { char *resp; int resp_retcode; };
struct PamConv {
    int (*conv)(int, const PamMessage **, PamResponse **, void *);
    void *appdata_ptr;
};
struct PamHandle;
enum { PAM_SUCCESS = 0, PAM_NEW_AUTHTOK_REQD = 12, PAM_CONV_ERR = 19, PAM_PROMPT_ECHO_OFF = 1, PAM_PROMPT_ECHO_ON = 2 };

using PamStart = int (*)(const char *, const char *, const PamConv *, PamHandle **);
using PamAuthenticate = int (*)(PamHandle *, int);
using PamAcctMgmt = int (*)(PamHandle *, int);
using PamEnd = int (*)(PamHandle *, int);

int conversation(int n, const PamMessage **msgs, PamResponse **resps, void *data)
{
    const char *password = static_cast<const char *>(data);
    auto *r = static_cast<PamResponse *>(calloc(size_t(n), sizeof(PamResponse)));
    if (!r) return PAM_CONV_ERR;
    for (int i = 0; i < n; ++i) {
        const int style = msgs[i]->msg_style;
        if (style == PAM_PROMPT_ECHO_OFF || style == PAM_PROMPT_ECHO_ON) {
            r[i].resp = strdup(password);
        } else if (style != 3 && style != 4) {      // komunikaty tekstowe/błędów pomijamy
            for (int j = 0; j < i; ++j) free(r[j].resp);
            free(r);
            return PAM_CONV_ERR;
        }
    }
    *resps = r;
    return PAM_SUCCESS;
}
}

Authenticator::Authenticator(QObject *parent) : QObject(parent)
{
    if (const passwd *pw = getpwuid(getuid())) m_user = QString::fromLocal8Bit(pw->pw_name);
    QLibrary lib(QStringLiteral("libpam.so.0"));
    const bool loaded = lib.load();
    lib.unload();
    // usługa PAM: KDE, potem zwykłe logowanie (zawierają system-auth); /etc/pam.d albo /usr/lib/pam.d (openSUSE)
    for (const char *svc : { "kscreensaver", "swaylock", "gtklock", "login", "su" })
        if (!Distro::pamServiceFile(QLatin1String(svc)).isEmpty()) { m_service = QLatin1String(svc); break; }
    m_available = loaded && !m_service.isEmpty() && !m_user.isEmpty();
    if (!m_available) qWarning("kafel: PAM niedostępny – blokada ekranu wyłączona");
}

bool Authenticator::tryPam(const QString &service, const QString &user, const QString &password, QString *error)
{
    QLibrary lib(QStringLiteral("libpam.so.0"));
    if (!lib.load()) { *error = QStringLiteral("brak libpam"); return false; }
    auto start = reinterpret_cast<PamStart>(lib.resolve("pam_start"));
    auto auth = reinterpret_cast<PamAuthenticate>(lib.resolve("pam_authenticate"));
    auto acct = reinterpret_cast<PamAcctMgmt>(lib.resolve("pam_acct_mgmt"));
    auto end = reinterpret_cast<PamEnd>(lib.resolve("pam_end"));
    if (!start || !auth || !end) { *error = QStringLiteral("niepełna libpam"); return false; }    // bez tłumaczenia

    const QByteArray pw = password.toUtf8();
    PamConv conv { conversation, const_cast<char *>(pw.constData()) };
    PamHandle *h = nullptr;
    int rc = start(service.toLocal8Bit().constData(), user.toLocal8Bit().constData(), &conv, &h);
    if (rc != PAM_SUCCESS) { *error = QStringLiteral("pam_start"); return false; }
    rc = auth(h, 0);
    if (rc == PAM_SUCCESS && acct) rc = acct(h, 0);
    if (rc == PAM_NEW_AUTHTOK_REQD) rc = PAM_SUCCESS;      // hasło dobre, tylko wygasło: o nowe zapyta następne logowanie
    end(h, rc);
    return rc == PAM_SUCCESS;
}

void Authenticator::authenticate(const QString &password)
{
    if (m_busy || !m_available) { emit finished(false); return; }
    m_busy = true;
    emit busyChanged();
    const QString service = m_service, user = m_user;
    auto *t = QThread::create([this, service, user, password] {
        QString err;
        const bool ok = tryPam(service, user, password, &err);
        QMetaObject::invokeMethod(this, [this, ok] {
            m_busy = false;
            emit busyChanged();
            emit finished(ok);
        }, Qt::QueuedConnection);
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
