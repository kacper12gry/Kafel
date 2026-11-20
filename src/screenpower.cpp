#include "screenpower.h"

#include <QCoreApplication>

#ifdef KAFEL_HAVE_KMS
#include "kms/kms.h"
#endif

ScreenPower::ScreenPower(QObject *parent) : QObject(parent)
{
#ifdef KAFEL_HAVE_KMS
    m_hardware = Kms::requested();
    if (m_hardware)
        Kms::setWakeHandler([this] {
            unblank();
            emit woke();
        });
#endif
    // wyjście z sesji przy wygaszonym ekranie: oddajemy konsolę z włączonym wyjściem
    connect(qApp, &QCoreApplication::aboutToQuit, this, &ScreenPower::unblank);
}

void ScreenPower::blank()
{
    if (m_blanked) return;
    m_blanked = true;
    qInfo("kafel: ekran wygaszony");
#ifdef KAFEL_HAVE_KMS
    if (m_hardware) Kms::setBlanked(true);
#endif
    emit blankedChanged();
}

void ScreenPower::unblank()
{
    if (!m_blanked) return;
    m_blanked = false;
    qInfo("kafel: ekran włączony");
#ifdef KAFEL_HAVE_KMS
    if (m_hardware) Kms::setBlanked(false);
#endif
    emit blankedChanged();
}
