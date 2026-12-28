#pragma once

// El ejemplo de un diagrama de proceso (docs/diagramas/README.md): sus números los calcula un
// test, que escribe el fragmento `<diagrama>.ejemplo.d2`.

#include <string_view>

namespace mz::test {

// Escribe `example` en `build_dir`/`file_name` y comprueba que la copia del repo, en
// `committed_dir`, sea igual. La del repo solo se lee: si no coincide, el test falla y dice qué
// copiar.
void expect_diagram_example(std::string_view file_name, std::string_view example,
                            std::string_view build_dir, std::string_view committed_dir);

} // namespace mz::test
