#include "input.hpp"
#include "tactil.hpp"

#include <chrono>

namespace
{
    PadState s_gamepad;

    // JKSV BACÁN: al soltar el stick rebota un instante hacia el lado contrario y eso contaba como otro toque.
    // Lo opuesto que aparece justo después de soltar una dirección no cuenta.
    constexpr uint64_t PARES[4][2] = {{HidNpadButton_StickLUp, HidNpadButton_StickLDown},
                                      {HidNpadButton_StickLDown, HidNpadButton_StickLUp},
                                      {HidNpadButton_StickLLeft, HidNpadButton_StickLRight},
                                      {HidNpadButton_StickLRight, HidNpadButton_StickLLeft}};
    std::chrono::steady_clock::time_point s_soltado[4]{};
    uint64_t s_ignorar{};

    void filtrar_rebote()
    {
        const auto ahora = std::chrono::steady_clock::now();
        for (int i = 0; i < 4; i++)
        {
            const uint64_t dir = PARES[i][0], opuesto = PARES[i][1];
            if ((s_gamepad.buttons_old & dir) && !(s_gamepad.buttons_cur & dir)) { s_soltado[i] = ahora; }
            const bool reciente = ahora - s_soltado[i] < std::chrono::milliseconds(200);
            if ((s_gamepad.buttons_cur & opuesto) && !(s_gamepad.buttons_old & opuesto) && reciente) { s_ignorar |= opuesto; }
        }
        // Mientras siga en el rebote, esa dirección no existe; al volver al centro se olvida.
        s_ignorar &= s_gamepad.buttons_cur;
        s_gamepad.buttons_cur &= ~s_ignorar;
    }
}

void input::initialize()
{
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&s_gamepad);
}

void input::update() noexcept
{
    padUpdate(&s_gamepad);
    filtrar_rebote();
}

bool input::button_pressed(HidNpadButton button) noexcept
{
    // JKSV BACÁN: tambien cuenta lo que manda la pantalla tactil.
    return ((s_gamepad.buttons_cur & button) && !(s_gamepad.buttons_old & button)) || (tactil::pulsados() & button);
}

bool input::button_held(HidNpadButton button) noexcept
{
    return ((s_gamepad.buttons_cur & button) && (s_gamepad.buttons_old & button)) || (tactil::mantenidos() & button);
}

bool input::button_released(HidNpadButton button) noexcept
{
    return ((s_gamepad.buttons_old & button) && !(s_gamepad.buttons_cur & button)) || (tactil::soltados() & button);
}
