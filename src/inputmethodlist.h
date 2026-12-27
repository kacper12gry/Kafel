#pragma once

#include <QStringList>
#include <QVariantList>

// Znane metody wprowadzania – wspólne dla powłoki (InputMethod) i Ustawień
namespace InputMethodList {
QStringList command(const QString &id);        // program i argumenty; puste = nie ma takiej albo nie jest zainstalowana
QString label(const QString &id);
QVariantList available();                      // [{ id, label, setup }] – zainstalowane; setup: program z ustawieniami albo ""
}
