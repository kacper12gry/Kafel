#pragma once

#include <QString>
#include <QStringList>

// Zmiana własnego hasła tak jak w terminalu: systemowy passwd na pseudoterminalu. Tylko on (setuid, PAM) może zmienić hasło
// bez hasła administratora, a przy okazji pilnuje zasad systemu i zmienia hasło pęku kluczy GNOME. Kafel tylko odpowiada na pytania.
namespace PasswordChange {

struct Result { bool ok = false; QString message; };       // message: po polsku, dla użytkownika

// Blokuje do końca (najwyżej timeoutMs) – wołać z osobnego wątku
Result run(const QString &program, const QStringList &arguments, const QString &current, const QString &next, int timeoutMs = 30000);
enum class Prompt { None, Current, New };
Prompt prompt(const QString &output);                      // pytanie na końcu tekstu (LC_ALL=C)
QString explain(const QString &output);                    // „BAD PASSWORD: …” i inne odmowy po polsku

}
