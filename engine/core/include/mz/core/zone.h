#pragma once

// Las macros que anotan funciones, para medirlas y para seguir su orden:
//
//   MZ_ZONE();         un sistema, un paso de un proceso: lo que corre pocas veces por frame
//   MZ_TRACE_ONLY();   lo que corre por elemento: por vértice, por triángulo, por arista
//   MZ_FRAME_MARK();   el fin de un frame, una sola vez, en el loop del juego
//   MZ_PLOT("alfa", alpha);   un número que cambia con el tiempo, como un gráfico con ese nombre.
//                             El nombre es un literal: Tracy guarda su dirección
//
// Las dos primeras van en la primera línea de la función. Qué hace cada una lo decide el preset
// (MZ_FUNCTION_TRACE y MZ_TRACY, en CMakePresets.json):
//
//                      debug     relwithdebinfo          release
//   MZ_ZONE            traza     zona de Tracy           nada
//   MZ_TRACE_ONLY      traza     nada                    nada
//   MZ_FRAME_MARK      nada      fin de frame de Tracy   nada
//   MZ_PLOT            nada      gráfico de Tracy        nada
//
// Una zona cuesta unos nanosegundos. Alrededor de una función que tarda eso mismo, mediría sobre
// todo a la propia zona, y miles por frame taparían lo que interesa ver: por eso hay dos.
//
// Este es el único archivo del engine que nombra a Tracy (lo revisa tools/ci/cpp-subset.sh).
// Cómo ver las zonas: docs/process/profiling.md.

#if MZ_FUNCTION_TRACE || MZ_TRACY
#include <source_location>
#endif

#if MZ_FUNCTION_TRACE

namespace mz::core::detail {

// Recibe cada función anotada, en el orden en que se llaman.
void trace_function(const std::source_location &where);

} // namespace mz::core::detail

#define MZ_TRACE_ONLY() ::mz::core::detail::trace_function(::std::source_location::current())
#define MZ_ZONE() MZ_TRACE_ONLY()
#define MZ_FRAME_MARK() static_cast<void>(0)
#define MZ_PLOT(name, value) static_cast<void>(0)

#elif MZ_TRACY

// La API de C y no Tracy.hpp, que trae el cliente entero: 79 000 líneas y alrededor de 1 s más de
// compilación por cada archivo que use una zona.
#include <tracy/TracyC.h>

namespace mz::core::detail {

// Tracy guarda la dirección de estos datos y los lee después, desde otro hilo: por eso MZ_ZONE los
// deja en una variable estática.
consteval ___tracy_source_location_data zone_place(const std::source_location &where) {
    return {.name = nullptr,
            .function = where.function_name(),
            .file = where.file_name(),
            .line = where.line(),
            .color = 0};
}

// La zona dura lo que vive el objeto: termina en cualquier return de la función.
class scoped_zone {
public:
    explicit scoped_zone(const ___tracy_source_location_data &place)
        : m_context(___tracy_emit_zone_begin(&place, 1)) {}
    ~scoped_zone() { ___tracy_emit_zone_end(m_context); }

    scoped_zone(const scoped_zone &) = delete;
    scoped_zone &operator=(const scoped_zone &) = delete;
    scoped_zone(scoped_zone &&) = delete;
    scoped_zone &operator=(scoped_zone &&) = delete;

private:
    TracyCZoneCtx m_context;
};

} // namespace mz::core::detail

#define MZ_ZONE()                                                                                  \
    static constexpr auto mz_zone_place =                                                          \
        ::mz::core::detail::zone_place(::std::source_location::current());                         \
    const ::mz::core::detail::scoped_zone mz_zone { mz_zone_place }
#define MZ_TRACE_ONLY() static_cast<void>(0)
#define MZ_FRAME_MARK() ___tracy_emit_frame_mark(nullptr)
#define MZ_PLOT(name, value) ___tracy_emit_plot_float(name, value)

#else

#define MZ_ZONE() static_cast<void>(0)
#define MZ_TRACE_ONLY() static_cast<void>(0)
#define MZ_FRAME_MARK() static_cast<void>(0)
#define MZ_PLOT(name, value) static_cast<void>(0)

#endif
