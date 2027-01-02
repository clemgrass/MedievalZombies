#pragma once

// Lo que los tests de memoria le preguntan al sistema operativo por su cuenta, sin pasar
// por el engine: el tamaño de página y el estado de cada página de un rango. Así un test no usa
// el código que prueba para comprobarlo. Cada sistema tiene su versión en
// src/system_<sistema>.cpp: mincore(2) en Linux, y QueryWorkingSetEx y VirtualQuery en Windows.

#include <cstddef>

namespace mz::test {

// El tamaño de página según el sistema.
std::size_t page_size();

// Cuántas páginas de [data, data + size) tienen RAM detrás. data tiene que estar alineado
// a página. Si el rango no está mapeado, el test falla.
std::size_t resident_pages(std::byte *data, std::size_t size);

// Cuántas páginas cubre un rango de `size` bytes que empieza en una página.
inline std::size_t page_count(std::size_t size) { return (size + page_size() - 1) / page_size(); }

// Si [data, data + size) sigue mapeado: así se ve que un bloque se devolvió al sistema operativo.
bool is_mapped(std::byte *data, std::size_t size);

} // namespace mz::test
