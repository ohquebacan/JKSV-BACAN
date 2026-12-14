#include "ui/Menu.hpp"

#include "config/config.hpp"
#include "graphics/colors.hpp"
#include "input.hpp"
#include "tactil.hpp"
#include "mathutil.hpp"
#include "ui/BoundingBox.hpp"

#include <algorithm>
#include <cmath>

//                      ---- Construction ----

ui::Menu::Menu(int x, int y, int width, int fontSize, int renderTargetHeight)
    : m_x(x)
    , m_y(y)
    , m_originalY(y)
    , m_width(width)
    , m_fontSize(fontSize)
    , m_renderTargetHeight(renderTargetHeight)
{
    Menu::calculate_alignments();
    Menu::initialize_transition();
    Menu::initialize_option_target();
    Menu::initialize_ui_elements();
    Menu::initialize_sounds();
}

//                      ---- Public functions ----

ui::Menu::~Menu() noexcept
{
    if (sm_activo == this) { sm_activo = nullptr; }
}

ui::Menu *ui::Menu::get_activo() noexcept { return sm_activo; }

void ui::Menu::tocar_fila(int x, int y, int w, int h, int indice)
{
    tactil::zona(x, y, w, h, [this, indice]() {
        if (indice < 0 || indice >= static_cast<int>(m_options.size())) { return; }
        Menu::set_selected(indice);
        tactil::pulsar(HidNpadButton_A);
    });
}

void ui::Menu::arrastrar_area(int x, int y, int w, int h, int paso)
{
    if (paso <= 0) { return; }
    tactil::area_arrastre(x, y, w, h, this, [this, paso](int dy, bool fin) {
        if (fin)
        {
            m_tactilInicio = -1;
            return;
        }
        const int total = m_options.size();
        if (total <= 0) { return; }
        if (m_tactilInicio < 0) { m_tactilInicio = m_selected; }
        const int nueva = std::clamp(m_tactilInicio - static_cast<int>(std::lround(static_cast<double>(dy) / paso)), 0, total - 1);
        if (nueva != m_selected)
        {
            Menu::set_selected(nueva);
            Menu::play_sound();
        }
    });
}

void ui::Menu::update(bool hasFocus)
{
    if (hasFocus) { sm_activo = this; }
    if (m_options.empty()) { return; }

    m_boundingBox->update(hasFocus);
    m_optionScroll->update(hasFocus);

    Menu::handle_input();
    Menu::update_scrolling();
    Menu::update_scroll_text();
    m_transition.update();
}

void ui::Menu::render(sdl::SharedTexture &target, bool hasFocus)
{
    if (m_options.empty()) { return; }

    // I hate doing this.
    const int optionSize = m_options.size();

    // Táctil: la lista se arrastra en píxeles y sigue de largo al soltar; mientras tanto, la elegida se queda
    // en lo que se ve. Tocar una opción la elige y pulsa A.
    tactil::Origen recorte(0, 0, 4096, m_renderTargetHeight);
    if (hasFocus && m_optionHeight > 0)
    {
        const int vista     = m_renderTargetHeight - m_originalY;
        const double maximo = static_cast<double>(optionSize) * m_optionHeight - vista;
        if (!m_tactil) { m_desp = m_originalY - m_transition.get_y(); }
        m_tactil = tactil::desliz(m_x, 0, m_width, m_renderTargetHeight, m_desp, maximo);
        if (m_tactil)
        {
            const int ty = static_cast<int>(std::lround(m_originalY - m_desp));
            m_transition.set_y(ty);
            m_transition.set_target_y(ty);
            const double dv = std::clamp(m_desp, 0.0, std::max(0.0, maximo)); // sin el estirón del borde
            const int pri   = std::max(0, static_cast<int>(std::ceil(dv / m_optionHeight - 0.01)));
            const int ult   = std::min(optionSize - 1, static_cast<int>(std::floor((dv + vista) / m_optionHeight + 0.01)) - 1);
            m_selected    = std::clamp(m_selected, pri, std::max(pri, ult));
            m_selTactil   = m_selected;
        }
    }
    const int y = m_transition.get_y();

    for (int i = 0, tempY = y; i < optionSize; i++, tempY += m_optionHeight)
    {
        if (tempY < -m_optionHeight) { continue; } // la opción cortada arriba también se dibuja
        else if (tempY > m_renderTargetHeight) { break; }

        if (hasFocus) { Menu::tocar_fila(m_x, tempY, m_width, m_optionHeight, i); }

        m_optionTarget->clear(colors::TRANSPARENT);

        // Rediseno: la elegida con fondo y una barra del color del tema (antes, un recuadro azul que
        // parpadeaba); las demas, con una linea fina debajo.
        if (i == m_selected)
        {
            sdl::render_rect_fill(m_optionTarget, 0, 2, m_width, m_optionHeight - 4, colors::DIALOG_DARK);
            sdl::render_rect_fill(m_optionTarget, 0, 2, 5, m_optionHeight - 4, hasFocus ? colors::BLUE_GREEN : colors::DIV_COLOR);
            m_optionScroll->render(m_optionTarget, hasFocus);
        }
        else
        {
            sdl::text::render(m_optionTarget, 24, m_textY, m_fontSize, sdl::text::NO_WRAP, colors::WHITE, m_options[i]);
            sdl::render_line(m_optionTarget, 16, m_optionHeight - 1, m_width - 16, m_optionHeight - 1, colors::DIV_COLOR);
        }
        // render target to target
        m_optionTarget->render(target, m_x, tempY);
    }
}

void ui::Menu::add_option(std::string_view newOption)
{
    // This is needed. The initialization is just a temporary one.
    if (m_options.empty()) { m_optionScroll->set_text(newOption, false); }
    m_options.push_back(newOption.data());
}

void ui::Menu::add_option(std::string &newOption)
{
    if (m_options.empty()) { m_optionScroll->set_text(std::string_view{newOption}, false); }
    m_options.push_back(std::move(newOption));
}

void ui::Menu::edit_option(int index, std::string_view newOption)
{
    const int optionSize = m_options.size();
    if (index < 0 || index >= optionSize) { return; }
    m_options[index] = newOption.data();
}

int ui::Menu::get_selected() const noexcept { return m_selected; }

void ui::Menu::set_selected(int selected)
{
    m_selected = selected;
    Menu::update_scroll_text();
}
void ui::Menu::set_x(int x) noexcept { m_x = x; }

void ui::Menu::set_y(int y) noexcept { m_y = y; }

void ui::Menu::set_width(int width) noexcept { m_width = width; }

void ui::Menu::reset(bool full)
{
    if (full)
    {
        m_selected = 0;
        m_transition.set_y(m_originalY);
        m_transition.set_target_y(m_originalY);
    }

    m_options.clear();
}

bool ui::Menu::is_empty() const noexcept { return m_options.empty(); }

void ui::Menu::play_sound() noexcept { sm_cursor->play(); }

//                      ---- Private functions ----

void ui::Menu::calculate_alignments() noexcept
{
    m_optionHeight      = std::floor(static_cast<double>(m_fontSize) * 1.8f);
    m_maxDisplayOptions = (m_renderTargetHeight - m_originalY) / m_optionHeight;
    m_scrollLength      = std::floor(static_cast<double>(m_maxDisplayOptions) / 2.0f);
    m_textY             = (m_optionHeight / 2) - (m_fontSize / 2);
}

void ui::Menu::initialize_transition() noexcept
{
    m_transition.set_x(m_x);
    m_transition.set_y(m_y);
    m_transition.set_target_x(m_x);
    m_transition.set_target_y(m_y);
    m_transition.set_threshold(m_transition.DEFAULT_THRESHOLD);
}

void ui::Menu::initialize_option_target()
{
    static int MENU_ID{};

    const std::string optionTargetName = "MENU_TARGET_" + std::to_string(MENU_ID++);
    m_optionTarget = sdl::TextureManager::load(optionTargetName, m_width, m_optionHeight, SDL_TEXTUREACCESS_TARGET);
}

void ui::Menu::initialize_ui_elements()
{
    // This is empty by default.
    static constexpr std::string_view EMPTY = {};

    m_boundingBox  = ui::BoundingBox::create(0, 0, m_width + 12, m_optionHeight + 12);
    m_optionScroll = ui::TextScroll::create(EMPTY,
                                            16,
                                            0,
                                            m_width,
                                            m_optionHeight,
                                            m_fontSize,
                                            colors::BLUE_GREEN,
                                            colors::TRANSPARENT,
                                            false);
}

void ui::Menu::initialize_sounds()
{
    static constexpr std::string_view CURSOR_NAME = "MenuCursor";
    static constexpr const char *CURSOR_PATH      = "romfs:/Sound/MenuCursor.wav";

    if (sm_cursor) { return; }
    sm_cursor = sdl::SoundManager::load(CURSOR_NAME, CURSOR_PATH);
}

void ui::Menu::update_scroll_text()
{
    const std::string_view text   = m_optionScroll->get_text();
    const std::string_view option = m_options[m_selected];
    if (text != option) { m_optionScroll->set_text(std::string_view{option}, false); }
}

void ui::Menu::handle_input()
{
    // Get the length of the menu.
    const int optionsSize = m_options.size();

    // Control bools.
    const bool upPressed        = input::button_pressed(HidNpadButton_AnyUp);
    const bool downPressed      = input::button_pressed(HidNpadButton_AnyDown);
    const bool leftPressed      = input::button_pressed(HidNpadButton_AnyLeft);
    const bool rightPressed     = input::button_pressed(HidNpadButton_AnyRight);
    const bool lShoulderPressed = input::button_pressed(HidNpadButton_L);
    const bool rShoulderPressed = input::button_pressed(HidNpadButton_R);

    // Wrapping conditions.
    const bool wrapEnd   = upPressed && m_selected - 1 < 0;
    const bool wrapBegin = downPressed && m_selected + 1 >= optionsSize;

    // This is used to tell whether or not to play the sound.
    const int previousSelected = m_selected;

    if (wrapEnd) { m_selected = optionsSize - 1; }
    else if (wrapBegin) { m_selected = 0; }
    else if (upPressed) { --m_selected; }
    else if (downPressed) { ++m_selected; }
    else if (leftPressed) { m_selected -= m_scrollLength; }
    else if (rightPressed) { m_selected += m_scrollLength; }
    else if (lShoulderPressed) { m_selected -= m_scrollLength * 3; }
    else if (rShoulderPressed) { m_selected += m_scrollLength * 3; }

    if (m_selected < 0) { m_selected = 0; }
    else if (m_selected >= optionsSize) { m_selected = optionsSize - 1; }

    if (m_selected != previousSelected) { Menu::play_sound(); }
}

void ui::Menu::update_scrolling()
{
    // Get the option count. Bail if the menu isn't long enough to need scrolling.
    const int optionsSize = m_options.size();
    if (optionsSize <= m_maxDisplayOptions) { return; }
    // Después de arrastrar con el dedo la lista se queda donde quedó, hasta que se mueva la elegida.
    if (m_tactil) { return; }
    if (m_selTactil >= 0)
    {
        if (m_selected == m_selTactil) { return; }
        m_selTactil = -1;
    }

    // This is where scrolling menu down (or upward) ends.
    const int endScrollPoint = optionsSize - (m_maxDisplayOptions - m_scrollLength);

    // This is the total number of items scrolled passed the length where scrolling needs to occur.
    const int scrolledItems = m_selected - m_scrollLength;

    // This is our updated target.
    int targetY{};
    // We need this for comparison later.
    const int previousTarget = m_transition.get_target_y();

    if (m_selected < m_scrollLength) { targetY = m_originalY; } // Don't bother. There's no point.
    // If the selected index is passed the point where we stop scrolling, set it to the position where we need to stop to keep
    // the menu in place.
    else if (m_selected >= endScrollPoint) { targetY = m_originalY - (optionsSize - m_maxDisplayOptions) * m_optionHeight; }
    // If the selected option is passed our scrolling length, calculate the new target.
    else if (m_selected >= m_scrollLength) { targetY = m_originalY - (scrolledItems * m_optionHeight); }

    // If our current target doesn't match the previous, update the target.
    if (targetY != previousTarget) { m_transition.set_target_y(targetY); }
}
