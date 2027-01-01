// Fixture: incluir windows.h y preguntar por el sistema fuera de engine/platform (ADR-0004). Nadie
// compila este archivo.

#include <windows.h>

#ifdef _WIN32
int main() { return 0; }
#endif
