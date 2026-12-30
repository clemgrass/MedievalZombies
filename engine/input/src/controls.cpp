#include "mz/input/controls.h"

namespace mz::input {

using platform::key;
using platform::mouse_button;

controls default_controls() {
    controls made;
    made.m_forward = bind(key::w);
    made.m_backward = bind(key::s);
    made.m_left = bind(key::a);
    made.m_right = bind(key::d);

    // E y espacio son para quien juega con trackpad.
    made[action::aim] = bind(mouse_button::right, key::e);
    made[action::attack] = bind(mouse_button::left, key::space);
    made[action::dodge] = bind(key::q);
    made[action::jog] = bind(key::left_shift);
    made[action::interact] = bind(key::f);
    made[action::pause] = bind(key::escape);
    // Las mismas de aceptar en un menú.
    made[action::skip] = bind(key::enter, key::space);
    // TODO(#152): la usa el corte de prueba, hasta que exista el tajo.
    made[action::test_cut] = bind(key::c);

    made[action::menu_up] = bind(key::arrow_up, key::w);
    made[action::menu_down] = bind(key::arrow_down, key::s);
    made[action::menu_left] = bind(key::arrow_left, key::a);
    made[action::menu_right] = bind(key::arrow_right, key::d);
    made[action::menu_accept] = bind(key::enter, key::space);
    made[action::menu_back] = bind(key::escape);
    return made;
}

} // namespace mz::input
