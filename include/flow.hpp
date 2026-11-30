#pragma once

#include "HMUI/FlowCoordinator.hpp"
#include "HMUI/ViewController.hpp"
#include "custom-types/shared/macros.hpp"

// The screen that opens from the "Custom Skybox" button in the Mods menu.
DECLARE_CLASS_CODEGEN(CustomSkybox, SkyboxFlowCoordinator, HMUI::FlowCoordinator) {
  DECLARE_INSTANCE_FIELD(HMUI::ViewController*, settingsView);

  DECLARE_OVERRIDE_METHOD_MATCH(void, DidActivate,
                                &HMUI::FlowCoordinator::DidActivate,
                                bool isFirstActivation, bool addedToHierarchy,
                                bool screenSystemEnabling);
  DECLARE_OVERRIDE_METHOD_MATCH(void, BackButtonWasPressed,
                                &HMUI::FlowCoordinator::BackButtonWasPressed,
                                HMUI::ViewController* topViewController);
};

namespace CustomSkybox {
// Opens the Custom Skybox screen.
void OpenMenu();
}  // namespace CustomSkybox
