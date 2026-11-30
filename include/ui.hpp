#pragma once

#include "HMUI/ViewController.hpp"

namespace CustomSkybox {
// Builds the settings screen (Settings > Mod Settings > Custom Skybox).
void OnSettingsActivate(HMUI::ViewController* self, bool firstActivation,
                        bool addedToHierarchy, bool screenSystemEnabling);
}  // namespace CustomSkybox
