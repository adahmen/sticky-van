// Prüft Entschlüsselung und Schlüsseleingabe mit dem öffentlichen Testschlüssel,
// auf dem Gerät mit der AES-Hardware. Gibt nie einen Schlüssel aus.
#pragma once

#include <string>

// where: woher der Aufruf kommt. ok bleibt nur true, wenn alles stimmt.
std::string selftest_run(const char *where, bool &ok);
