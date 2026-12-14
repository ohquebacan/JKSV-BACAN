#include "appstates/CloudFolderPickerState.hpp"
#include "tactil.hpp"

#include "appstates/BackupMenuState.hpp"
#include "config/config.hpp"
#include "graphics/colors.hpp"
#include "ui/ListaSecciones.hpp"
#include "graphics/screen.hpp"
#include "input.hpp"
#include "keyboard/keyboard.hpp"
#include "remote/remote.hpp"
#include "strings/strings.hpp"
#include "stringutil.hpp"
#include "ui/PopMessageManager.hpp"

#include <array>
#include <string>

namespace
{
    constexpr std::string_view PICKER_TARGET = "CloudFolderPickerTarget";
}

//                      ---- Construction ----

CloudFolderPickerState::CloudFolderPickerState(data::TitleInfo *titleInfo, BackupMenuState *spawning)
    : m_titleInfo(titleInfo)
    , m_spawning(spawning)
    , m_renderTarget(sdl::TextureManager::load(PICKER_TARGET, 1080, 555, SDL_TEXTUREACCESS_TARGET))
    , m_controlGuide(ui::ControlGuide::create(strings::get_by_name(strings::names::CONTROL_GUIDES, 3)))
{
    m_menu = ui::Menu::create(16, 10, 1040, 23, 555);
    CloudFolderPickerState::build_list();
}

//                      ---- Public functions ----

void CloudFolderPickerState::update()
{
    const bool hasFocus = BaseState::has_focus();

    m_menu->update(hasFocus);
    m_controlGuide->update(hasFocus);

    if (input::button_pressed(HidNpadButton_A))
    {
        int row = m_menu->get_selected();

        // Optional first row clears the assignment (only present when a custom path exists).
        if (m_hasClearOption)
        {
            if (row == 0) { CloudFolderPickerState::clear_assignment(); return; }
            row -= 1; // shift so the rest of the rows map the same as without the clear option
        }

        if (row == 0) { CloudFolderPickerState::create_new(); } // "[ + Create new ]"
        else { CloudFolderPickerState::associate(row - 1); }     // pick an existing folder
    }
    else if (input::button_pressed(HidNpadButton_B)) { BaseState::deactivate(); }
}

void CloudFolderPickerState::sub_update() { m_controlGuide->sub_update(); }

void CloudFolderPickerState::render()
{
    const bool hasFocus = BaseState::has_focus();

    m_renderTarget->clear(colors::TRANSPARENT);
    {
        tactil::Origen origen(160, 104, 1080, 555); // tactil: donde se pega la lista
        m_menu->render(m_renderTarget, hasFocus);
    }

    // Rediseno: marco comun con el titulo; la lista usa el menu nuevo.
    ui::lista::marco(strings::tr("This game's cloud folder", "Carpeta de la nube de este juego"));
    m_renderTarget->render(sdl::Texture::Null, 160, 104);
    m_controlGuide->render(sdl::Texture::Null, hasFocus);
}

//                      ---- Private functions ----

void CloudFolderPickerState::build_list()
{
    remote::Storage *remote = remote::get_remote_storage();
    if (!remote)
    {
        m_menu->add_option(strings::tr("No cloud configured.", "No hay nube configurada."));
        return;
    }

    // If this game already has a manual assignment, offer to drop it and go back to the real game name
    // (useful now that decompressed NACPs expose the correct name for games that were once "broken").
    if (config::has_custom_path(m_titleInfo->get_application_id()))
    {
        m_hasClearOption = true;
        m_menu->add_option(strings::tr("[ Use this game's real name ]", "[ Usar el nombre real del juego ]"));
    }

    // First option always lets the user type a brand-new name.
    m_menu->add_option(strings::tr("[ + Create new (type a name) ]", "[ + Crear nueva (escribir nombre) ]"));

    // Then the cloud's existing root-level folders (in-memory listing; no network on the main thread).
    remote->return_to_root();
    remote::Storage::DirectoryListing rootItems;
    remote->get_directory_listing(rootItems);

    for (remote::Item *item : rootItems)
    {
        if (!item->is_directory()) { continue; }
        m_folderNames.emplace_back(item->get_name());
        m_menu->add_option(std::string(item->get_name()));
    }
}

void CloudFolderPickerState::associate(int index)
{
    if (index < 0 || index >= static_cast<int>(m_folderNames.size())) { return; }
    CloudFolderPickerState::apply_name(m_folderNames[index].c_str());
}

void CloudFolderPickerState::create_new()
{
    std::array<char, 0x200> buffer = {0};
    if (!keyboard::get_input(SwkbdType_Normal, "", strings::tr("Folder name for this game", "Nombre de la carpeta para este juego"), buffer.data(), buffer.size() - 1))
    {
        return;
    }

    std::array<char, 0x200> safe = {0};
    const bool ok                = stringutil::sanitize_string_for_path(buffer.data(), safe.data(), safe.size());
    if (!ok || safe[0] == '\0')
    {
        ui::PopMessageManager::push_message(ui::PopMessageManager::DEFAULT_TICKS, strings::tr("Invalid name.", "Nombre invalido."));
        return;
    }
    CloudFolderPickerState::apply_name(safe.data());
}

void CloudFolderPickerState::apply_name(const char *name)
{
    // Point this game at the folder name (used for local + cloud). reinitialize_remote() creates the cloud
    // folder if it doesn't exist yet, so "create new" and "pick existing" both work.
    m_titleInfo->set_path_safe_title(name);
    config::add_custom_path(m_titleInfo->get_application_id(), name);
    config::save();

    ui::PopMessageManager::push_message(ui::PopMessageManager::DEFAULT_TICKS,
                                        stringutil::get_formatted_string(strings::tr("Linked to: %s", "Asociado a: %s"), name));

    if (m_spawning) { m_spawning->reinitialize_remote(); }
    BaseState::deactivate();
}

void CloudFolderPickerState::clear_assignment()
{
    // Drop the manual mapping and recompute the title from the real NACP name (the same logic JKSV uses
    // for any normal game). reinitialize_remote() then re-points local + cloud at the real-name folder.
    config::remove_custom_path(m_titleInfo->get_application_id());
    config::save();
    m_titleInfo->refresh_path_safe_title();

    ui::PopMessageManager::push_message(
        ui::PopMessageManager::DEFAULT_TICKS,
        stringutil::get_formatted_string(strings::tr("Using real name: %s", "Usando nombre real: %s"),
                                         m_titleInfo->get_path_safe_title()));

    if (m_spawning) { m_spawning->reinitialize_remote(); }
    BaseState::deactivate();
}
