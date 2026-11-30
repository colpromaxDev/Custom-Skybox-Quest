#include "main.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/MainMenuViewController.hpp"
#include "GlobalNamespace/MultiplayerLobbyController.hpp"
#include "bsml/shared/BSML.hpp"
#include "custom-types/shared/register.hpp"
#include "flow.hpp"
#include "scotland2/shared/modloader.h"
#include "settings.hpp"
#include "skybox.hpp"
#include "ui.hpp"

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};
// Stores the ID and version of our mod, and is sent to
// the modloader upon startup

// Loads the config from disk using our modInfo, then returns it for use
// other config tools such as config-utils don't use this config, so it can be
// removed if those are in use
Configuration &getConfig() {
  static Configuration config(modInfo);
  return config;
}

// Called at the early stages of game loading
MOD_EXTERN_FUNC void setup(CModInfo *info) noexcept {
  *info = modInfo.to_c();

  getConfig().Load();

  // File logging
  Paper::Logger::RegisterFileContextId(PaperLogger.tag);

  PaperLogger.info("Completed setup!");
}

// A song just started: apply the skybox in the game scene.
MAKE_HOOK_MATCH(SongStart, &GlobalNamespace::AudioTimeSyncController::Start,
                void, GlobalNamespace::AudioTimeSyncController *self) {
  SongStart(self);
  CustomSkybox::Apply(CustomSkybox::Scene::Song);
}

// Every frame of a song: lets the mod save camera info a few seconds in.
MAKE_HOOK_MATCH(SongUpdate, &GlobalNamespace::AudioTimeSyncController::Update,
                void, GlobalNamespace::AudioTimeSyncController *self) {
  SongUpdate(self);
  CustomSkybox::OnSongFrame();
}

// The multiplayer lobby opened: save its objects to a file so the lobby's
// floor can be found by name (Mods/CustomSkybox/scene_dump_lobby.txt).
MAKE_HOOK_MATCH(LobbyActivated,
                &GlobalNamespace::MultiplayerLobbyController::ActivateMultiplayerLobby,
                void, GlobalNamespace::MultiplayerLobbyController *self) {
  LobbyActivated(self);
  CustomSkybox::DumpLobby();
}

// The main menu was shown: apply the skybox in the menu scene.
MAKE_HOOK_MATCH(MenuShown, &GlobalNamespace::MainMenuViewController::DidActivate,
                void, GlobalNamespace::MainMenuViewController *self,
                bool firstActivation, bool addedToHierarchy,
                bool screenSystemEnabling) {
  MenuShown(self, firstActivation, addedToHierarchy, screenSystemEnabling);
  CustomSkybox::Apply(CustomSkybox::Scene::Menu);
}

// Called later on in the game loading - a good time to install function hooks
MOD_EXTERN_FUNC void late_load() noexcept {
  il2cpp_functions::Init();
  custom_types::Register::AutoRegister();
  BSML::Init();
  CustomSkybox::LoadSettings();

  PaperLogger.info("Installing hooks...");
  INSTALL_HOOK(PaperLogger, SongStart);
  INSTALL_HOOK(PaperLogger, SongUpdate);
  INSTALL_HOOK(PaperLogger, LobbyActivated);
  INSTALL_HOOK(PaperLogger, MenuShown);
  PaperLogger.info("Installed all hooks!");

  // "Custom Skybox" button in the Mods menu on the left of the main menu.
  BSML::Register::RegisterMenuButton("Custom Skybox", "Open Custom Skybox",
                                     []() { CustomSkybox::OpenMenu(); });
}
