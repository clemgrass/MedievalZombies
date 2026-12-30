#pragma once

// fixed_timestep: cuántos pasos de simulación tocan en cada frame.
//
// La simulación avanza siempre de a 1/60 s, sin importar cuánto tarde un frame: así es estable
// y repetible. El tiempo real entra a un acumulador, y cada paso saca de ahí su duración. Lo
// que no alcanza para un paso entero espera al frame siguiente:
//
//   frame de 25 ms   acumulador: 25 ms    → 1 paso, sobran 8,3 ms: alfa 0,5
//   frame de 25 ms   acumulador: 33,3 ms  → 2 pasos, no sobra nada: alfa 0
//
// El alfa es esa sobra, medida en pasos: el render dibuja a esa altura entre el paso anterior y
// el actual (transform.h).
//
// Un frame lento pide más pasos, y más pasos hacen más lento al siguiente: la espiral de la
// muerte. La cortan dos topes, y en una máquina que no da abasto el juego va en cámara lenta en
// vez de congelarse. Con 8 pasos (133 ms) el de 250 ms no llega a actuar; importa si max_steps
// sube a 15 o más.
//
// No lee el reloj: recibe la hora. Los tests le pasan la suya.

#include <cstdint>

namespace mz::core {

class fixed_timestep {
public:
    static constexpr std::uint64_t steps_per_second = 60;
    static constexpr std::uint32_t max_steps = 8;
    static constexpr std::uint64_t max_frame_ns = 250'000'000;
    // Lo que dura un paso, para las cuentas de la simulación.
    static constexpr float step_seconds = 1.0F / static_cast<float>(steps_per_second);

    // `now_ns` es la hora de un reloj monotónico, como platform::context::now_ns().
    explicit fixed_timestep(std::uint64_t now_ns) : m_last_ns(now_ns) {}

    // Suma el tiempo desde la última llamada y devuelve cuántos pasos corren en este frame, de 0
    // a max_steps. Si después de max_steps queda otro paso entero, descarta todo lo que sobra.
    [[nodiscard]] std::uint32_t advance(std::uint64_t now_ns);

    // El frame no corre pasos y su tiempo no cuenta: la ventana minimizada hoy, y después la
    // pausa y la espera de una zona. El alfa no cambia, así que la imagen queda quieta.
    void hold(std::uint64_t now_ns);

    // Cuándo termina uno de los pasos del último advance(), en la misma hora que `now_ns`.
    // `steps_after` es cuántos corren después de él en el mismo frame: 0 para el último. Con esto
    // se sabe a qué paso pertenece algo que pasó en un instante: al primero que termina después.
    //
    // Lo que dura un paso no es un número entero de nanosegundos, así que se redondea hacia
    // arriba: para una hora entera, estar antes del final redondeado o del exacto es lo mismo.
    //
    // Después de un tirón que descarta tiempo, los pasos cubren lo más reciente.
    [[nodiscard]] std::uint64_t step_end_ns(std::uint32_t steps_after) const;

    // Qué parte de un paso quedó en el acumulador, en [0, 1).
    [[nodiscard]] float alpha() const;

private:
    // Un paso de 1/60 s no es un número entero de nanosegundos. En unidades de 1/60 de
    // nanosegundo sí: el tiempo entra multiplicado por 60, un paso vale mil millones, y no hay
    // redondeo que se acumule.
    static constexpr std::uint64_t step_units = 1'000'000'000;

    std::uint64_t m_last_ns;
    std::uint64_t m_accumulated = 0;
};

} // namespace mz::core
