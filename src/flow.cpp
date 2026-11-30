#include "flow.hpp"

#include "GlobalNamespace/MainFlowCoordinator.hpp"
#include "bsml/shared/BSML.hpp"
#include "bsml/shared/Helpers/creation.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "main.hpp"
#include "ui.hpp"

DEFINE_TYPE(CustomSkybox, SkyboxFlowCoordinator);

void CustomSkybox::SkyboxFlowCoordinator::DidActivate(bool isFirstActivation,
                                                      bool addedToHierarchy,
                                                      bool screenSystemEnabling) {
  if (isFirstActivation) {
    SetTitle("Custom Skybox", HMUI::ViewController::AnimationType::In);
    set_showBackButton(true);

    settingsView = BSML::Helpers::CreateViewController<HMUI::ViewController*>();
    // Fill the screen with the switches and the background list.
    CustomSkybox::OnSettingsActivate(settingsView, true, addedToHierarchy,
                                     screenSystemEnabling);
  }
  ProvideInitialViewControllers(settingsView, nullptr, nullptr, nullptr, nullptr);
}

void CustomSkybox::SkyboxFlowCoordinator::BackButtonWasPressed(
    HMUI::ViewController* topViewController) {
  BSML::Helpers::GetMainFlowCoordinator()->DismissFlowCoordinator(
      this, HMUI::ViewController::AnimationDirection::Horizontal, nullptr, false);
}

void CustomSkybox::OpenMenu() {
  auto flow = BSML::Helpers::CreateFlowCoordinator<CustomSkybox::SkyboxFlowCoordinator*>();
  BSML::Helpers::GetMainFlowCoordinator()->PresentFlowCoordinator(
      flow, nullptr, HMUI::ViewController::AnimationDirection::Horizontal, false,
      false);
}
