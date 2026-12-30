// Nombra a Tracy fuera de mz/core/zone.h, donde solo se usa MZ_ZONE. El chequeo busca en el
// texto: este archivo nunca se compila.

#include <tracy/Tracy.hpp>

void step() { ZoneScoped; }
