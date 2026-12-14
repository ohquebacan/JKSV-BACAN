#include "tactil.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

namespace
{
    /// @brief Píxeles que se puede mover el dedo antes de que un toque pase a ser arrastre.
    constexpr int HOLGURA = 18;

    struct Rect
    {
            int x, y, w, h;
            bool dentro(int px, int py) const noexcept { return px >= x && py >= y && px < x + w && py < y + h; }
    };

    enum class Tipo : uint8_t
    {
        Toque,
        Boton,
        Mantener,
        Arrastre
    };

    struct Zona
    {
            Rect r;
            Tipo tipo;
            std::function<void()> fn{};
            HidNpadButton boton{};
            const void *id{};
            std::function<void(int, bool)> arrastre{};
    };

    struct Marco
    {
            int x, y;
            bool recorta;
            Rect clip;
    };

    std::vector<Zona> s_zonas{};
    std::vector<Marco> s_origen{};

    bool s_conservar{};

    uint64_t s_pulsados{}, s_mantenidos{}, s_soltados{};

    bool s_listo{}, s_abajo{}, s_arrastrando{}, s_manteniendo{};
    int s_sx{}, s_sy{}, s_lx{}, s_ly{};
    const void *s_arrastreId{};
    HidNpadButton s_botonMantenido{};

    /// @brief Corre y recorta un rectángulo según el origen actual. false si no queda nada.
    bool ajustar(Rect &r)
    {
        if (s_origen.empty()) { return r.w > 0 && r.h > 0; }
        const Marco &m = s_origen.back();
        r.x += m.x;
        r.y += m.y;
        if (m.recorta)
        {
            const int x2 = std::min(r.x + r.w, m.clip.x + m.clip.w);
            const int y2 = std::min(r.y + r.h, m.clip.y + m.clip.h);
            r.x          = std::max(r.x, m.clip.x);
            r.y          = std::max(r.y, m.clip.y);
            r.w          = x2 - r.x;
            r.h          = y2 - r.y;
        }
        return r.w > 0 && r.h > 0;
    }

    void anotar(Zona z)
    {
        if (!ajustar(z.r)) { return; }
        s_zonas.push_back(std::move(z));
    }

    /// @brief La zona de más arriba (la última anotada) en ese punto, sin contar las de arrastre.
    const Zona *buscar(int x, int y)
    {
        for (auto it = s_zonas.rbegin(); it != s_zonas.rend(); ++it)
        {
            if (it->tipo != Tipo::Arrastre && it->r.dentro(x, y)) { return &*it; }
        }
        return nullptr;
    }

    const Zona *buscar_arrastre(int x, int y)
    {
        for (auto it = s_zonas.rbegin(); it != s_zonas.rend(); ++it)
        {
            if (it->tipo == Tipo::Arrastre && it->r.dentro(x, y)) { return &*it; }
        }
        return nullptr;
    }

    const Zona *buscar_id(const void *id)
    {
        for (auto it = s_zonas.rbegin(); it != s_zonas.rend(); ++it)
        {
            if (it->tipo == Tipo::Arrastre && it->id == id) { return &*it; }
        }
        return nullptr;
    }
} // namespace

void tactil::actualizar()
{
    s_pulsados = s_mantenidos = s_soltados = 0;

    if (!s_listo)
    {
        hidInitializeTouchScreen();
        s_listo = true;
    }
    HidTouchScreenState estado{};
    const bool abajo = hidGetTouchScreenStates(&estado, 1) > 0 && estado.count > 0;
    const int x      = abajo ? static_cast<int>(estado.touches[0].x) : 0;
    const int y      = abajo ? static_cast<int>(estado.touches[0].y) : 0;

    if (abajo && !s_abajo)
    {
        s_abajo       = true;
        s_arrastrando = false;
        s_manteniendo = false;
        s_sx = s_lx = x;
        s_sy = s_ly = y;
        s_arrastreId = nullptr;

        const Zona *z = buscar(x, y);
        if (z && z->tipo == Tipo::Mantener)
        {
            s_manteniendo    = true;
            s_botonMantenido = z->boton;
            s_pulsados |= z->boton;
            return;
        }
        if (const Zona *a = buscar_arrastre(x, y)) { s_arrastreId = a->id; }
        return;
    }

    if (abajo && s_abajo)
    {
        s_lx = x;
        s_ly = y;
        if (s_manteniendo)
        {
            s_mantenidos |= s_botonMantenido;
            return;
        }
        if (!s_arrastrando && (std::abs(x - s_sx) > HOLGURA || std::abs(y - s_sy) > HOLGURA)) { s_arrastrando = true; }
        if (s_arrastrando && s_arrastreId)
        {
            // La lista tiene que seguir en pantalla (se busca en lo dibujado el último cuadro).
            const Zona *a = buscar_id(s_arrastreId);
            if (!a)
            {
                s_arrastreId = nullptr;
                return;
            }
            auto fn = a->arrastre;
            fn(y - s_sy, false);
        }
        return;
    }

    if (!abajo && s_abajo)
    {
        s_abajo = false;
        if (s_manteniendo)
        {
            s_manteniendo = false;
            s_soltados |= s_botonMantenido;
            return;
        }
        if (s_arrastrando)
        {
            if (s_arrastreId)
            {
                if (const Zona *a = buscar_id(s_arrastreId))
                {
                    auto fn = a->arrastre;
                    fn(s_ly - s_sy, true);
                }
            }
            s_arrastreId = nullptr;
            return;
        }

        const Zona *z = buscar(s_sx, s_sy);
        if (!z) { return; }
        if (z->tipo == Tipo::Boton) { s_pulsados |= z->boton; }
        else if (z->tipo == Tipo::Toque)
        {
            auto fn = z->fn; // puede cambiar lo anotado
            if (fn) { fn(); }
        }
    }
}

void tactil::nuevo_estado()
{
    s_origen.clear();
    if (s_conservar)
    {
        s_conservar = false;
        return;
    }
    s_zonas.clear();
}

void tactil::conservar() { s_conservar = true; }

void tactil::zona(int x, int y, int w, int h, std::function<void()> fn)
{
    anotar(Zona{Rect{x, y, w, h}, Tipo::Toque, std::move(fn)});
}

void tactil::zona_boton(int x, int y, int w, int h, HidNpadButton boton)
{
    Zona z{Rect{x, y, w, h}, Tipo::Boton};
    z.boton = boton;
    anotar(std::move(z));
}

void tactil::zona_mantener(int x, int y, int w, int h, HidNpadButton boton)
{
    Zona z{Rect{x, y, w, h}, Tipo::Mantener};
    z.boton = boton;
    anotar(std::move(z));
}

void tactil::area_arrastre(int x, int y, int w, int h, const void *id, std::function<void(int, bool)> fn)
{
    Zona z{Rect{x, y, w, h}, Tipo::Arrastre};
    z.id       = id;
    z.arrastre = std::move(fn);
    anotar(std::move(z));
}

void tactil::pulsar(HidNpadButton boton) { s_pulsados |= boton; }

uint64_t tactil::pulsados() noexcept { return s_pulsados; }

uint64_t tactil::mantenidos() noexcept { return s_mantenidos; }

uint64_t tactil::soltados() noexcept { return s_soltados; }

tactil::Origen::Origen(int x, int y, int w, int h)
{
    Marco m{x, y, false, Rect{0, 0, 0, 0}};
    if (!s_origen.empty())
    {
        const Marco &p = s_origen.back();
        m.x += p.x;
        m.y += p.y;
        m.recorta = p.recorta;
        m.clip    = p.clip;
    }
    if (w >= 0 && h >= 0)
    {
        Rect r{m.x, m.y, w, h};
        if (m.recorta)
        {
            const int x2 = std::min(r.x + r.w, m.clip.x + m.clip.w);
            const int y2 = std::min(r.y + r.h, m.clip.y + m.clip.h);
            r.x          = std::max(r.x, m.clip.x);
            r.y          = std::max(r.y, m.clip.y);
            r.w          = std::max(0, x2 - r.x);
            r.h          = std::max(0, y2 - r.y);
        }
        m.recorta = true;
        m.clip    = r;
    }
    s_origen.push_back(m);
}

tactil::Origen::~Origen()
{
    if (!s_origen.empty()) { s_origen.pop_back(); }
}
