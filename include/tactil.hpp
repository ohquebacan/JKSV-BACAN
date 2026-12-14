#pragma once
#include <switch.h>

#include <functional>

/* JKSV BACÁN: pantalla táctil.
   Cada cuadro, al dibujar, las pantallas anotan lo que se puede tocar (en coordenadas de la
   pantalla, 1280x720). Al cuadro siguiente, antes de actualizar, se resuelve el toque:
   - tocar una zona hace lo suyo (por lo general: elegir eso y pulsar A);
   - arrastrar sobre una lista la desplaza;
   - las zonas de botón mandan ese botón como si se pulsara en el mando.
   Solo cuentan las zonas de la pantalla de arriba: se vacían antes de dibujar cada una. */
namespace tactil
{
    /// @brief Lee la pantalla táctil y resuelve el toque. Después de input::update().
    void actualizar();

    /// @brief Antes de dibujar cada pantalla: lo anotado por la de abajo deja de contar.
    void nuevo_estado();

    /// @brief Lo anotado hasta ahora sigue contando debajo de la próxima pantalla (la barra lateral).
    void conservar();

    /// @brief Al tocar (y soltar sin arrastrar) dentro, se llama a fn.
    void zona(int x, int y, int w, int h, std::function<void()> fn);

    /// @brief Al tocar dentro, se pulsa ese botón.
    void zona_boton(int x, int y, int w, int h, HidNpadButton boton);

    /// @brief Mientras el dedo esté apoyado dentro, el botón queda pulsado (para «mantener A»).
    void zona_mantener(int x, int y, int w, int h, HidNpadButton boton);

    /// @brief Arrastrar empezando dentro: fn(dy desde que empezó, fin). id identifica la lista.
    void area_arrastre(int x, int y, int w, int h, const void *id, std::function<void(int dy, bool fin)> fn);

    /// @brief Lista con desplazamiento suave (en píxeles): el dedo la arrastra 1:1, al soltar sigue de largo y
    ///        frena sola, y en los bordes estira un poco y vuelve. Llamar una vez por cuadro al dibujar.
    /// @param scroll Píxeles corridos (los guarda la pantalla; también identifica la lista).
    /// @param maximo Hasta dónde se puede correr.
    /// @return true mientras manda el dedo o la inercia: la pantalla no mueve la lista hacia lo elegido y deja
    ///         lo elegido dentro de lo que se ve.
    bool desliz(int x, int y, int w, int h, double &scroll, double maximo);

    /// @brief Corta la inercia de esa lista (al cambiar de filtro, por ejemplo).
    void desliz_parar(const double &scroll);

    /// @brief Pulsa un botón en este cuadro, como si viniera del mando.
    void pulsar(HidNpadButton boton);

    /// @brief Botones que manda el táctil (los lee input).
    uint64_t pulsados() noexcept;
    uint64_t mantenidos() noexcept;
    uint64_t soltados() noexcept;

    /// @brief Lo que se dibuja dentro va en una textura que se pega en (x, y) de la pantalla, recortada
    ///        a w x h (-1: sin recorte). Mientras viva, las zonas se corren y se recortan.
    class Origen
    {
        public:
            Origen(int x, int y, int w = -1, int h = -1);
            ~Origen();
            Origen(const Origen &)            = delete;
            Origen &operator=(const Origen &) = delete;
    };
} // namespace tactil
