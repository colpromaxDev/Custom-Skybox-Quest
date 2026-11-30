#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "TMPro/TextMeshProUGUI.hpp"
#include "UnityEngine/Component.hpp"
#include "UnityEngine/GameObject.hpp"
#include "bsml/shared/BSML-Lite.hpp"
#include "main.hpp"
#include "settings.hpp"
#include "skybox.hpp"

namespace CustomSkybox {
namespace {
UnityEngine::Component* resolutionSetting = nullptr;

// Shows the resolution (for example "1080p") in the middle of the arrow control.
void ShowResolutionText(int index) {
  if (!resolutionSetting) return;
  auto& steps = ResolutionSteps();
  auto texts =
      resolutionSetting->get_gameObject()->GetComponentsInChildren<TMPro::TextMeshProUGUI*>(true);
  if (texts.size() == 0) return;
  // The value text is the last one (the name "Resolution" is the first).
  texts[texts.size() - 1]->set_text(steps[index].first);
}

// Moves to a resolution step, saves it and reloads the image.
void SetResolutionIndex(int index) {
  auto& steps = ResolutionSteps();
  index = std::max(0, std::min(index, static_cast<int>(steps.size()) - 1));
  ShowResolutionText(index);
  if (index == GetSettings().resolutionIndex) return;
  GetSettings().resolutionIndex = index;
  SaveSettings();
  ReloadImage();
}
}  // namespace

void OnSettingsActivate(HMUI::ViewController* self, bool firstActivation,
                        bool addedToHierarchy, bool screenSystemEnabling) {
  if (!firstActivation) return;

  auto parent = BSML::Lite::CreateScrollableSettingsContainer(self->get_transform());
  auto& s = GetSettings();

  // Names must stay alive as long as the dropdown exists.
  static std::vector<std::string> names;
  names.clear();
  for (auto& f : ListImages()) names.push_back(f.filename().string());
  bool hasImages = !names.empty();

  if (!hasImages) {
    BSML::Lite::CreateText(
        parent->get_transform(),
        "No images found. Put 360 .png, .jpg or .gif images (4K recommended) in "
        "/sdcard/ModData/com.beatgames.beatsaber/Mods/CustomBackgrounds/");
  }

  // Master switch: cannot be turned on without images.
  auto enable = BSML::Lite::CreateToggle(
      parent->get_transform(), "Enable Custom Skybox", s.enabled && hasImages,
      [](bool value) {
        auto& st = GetSettings();
        st.enabled = value && HasImages();
        SaveSettings();
        Apply(Scene::Menu);
      });
  enable->toggle->set_interactable(hasImages);

  // List of backgrounds to pick from.
  if (hasImages) {
    std::string current = s.selectedImage;
    if (std::find(names.begin(), names.end(), current) == names.end()) {
      current = names[0];
    }
    std::vector<std::string_view> options(names.begin(), names.end());
    BSML::Lite::CreateDropdown(parent->get_transform(), "Background", current,
                               options, [](StringW value) {
                                 SelectImage(static_cast<std::string>(value));
                               });
  }

  // Resolution of the image: 480p up to 12K, with left/right arrows.
  {
    auto& steps = ResolutionSteps();
    int index = std::max(0, std::min(s.resolutionIndex, static_cast<int>(steps.size()) - 1));
    auto resolution = BSML::Lite::CreateIncrementSetting(
        parent->get_transform(), "Resolution", 0, 1.0f, static_cast<float>(index), 0.0f,
        static_cast<float>(steps.size() - 1), [](float value) {
          SetResolutionIndex(static_cast<int>(std::lround(value)));
        });
    resolutionSetting = resolution;
    ShowResolutionText(index);
  }

  // Turn the image left/right. 0 = centered.
  auto rotationSlider = BSML::Lite::CreateSliderSetting(
      parent->get_transform(), "Rotation (0 = centered)", 1.0f,
      static_cast<float>(s.rotation), -180.0f, 180.0f, [](float value) {
        GetSettings().rotation = static_cast<int>(value);
        SaveSettings();
        ApplyRotation();
      });

  // One tap back to the middle.
  BSML::Lite::CreateUIButton(parent->get_transform(), "Center image",
                             [rotationSlider]() {
                               GetSettings().rotation = 0;
                               SaveSettings();
                               ApplyRotation();
                               rotationSlider->set_Value(0.0f);
                             });

  BSML::Lite::CreateToggle(parent->get_transform(), "Use in main menu",
                           s.applyInMenu, [](bool value) {
                             GetSettings().applyInMenu = value;
                             SaveSettings();
                             Apply(Scene::Menu);
                           });

  BSML::Lite::CreateToggle(parent->get_transform(), "Use in songs",
                           s.applyInSong, [](bool value) {
                             GetSettings().applyInSong = value;
                             SaveSettings();
                           });

  BSML::Lite::CreateToggle(parent->get_transform(), "Hide menu environment",
                           s.hideInMenu, [](bool value) {
                             GetSettings().hideInMenu = value;
                             SaveSettings();
                             Apply(Scene::Menu);
                           });

  BSML::Lite::CreateToggle(parent->get_transform(),
                           "Multiplayer floor (needs Hide menu environment)",
                           s.showMenuFloor, [](bool value) {
                             GetSettings().showMenuFloor = value;
                             SaveSettings();
                             RefreshEnvironment();
                           });

  BSML::Lite::CreateToggle(parent->get_transform(), "Hide song environment",
                           s.hideInSong, [](bool value) {
                             GetSettings().hideInSong = value;
                             SaveSettings();
                           });

  BSML::Lite::CreateToggle(parent->get_transform(),
                           "Show Track When Song Environment Hidden", s.showTrack,
                           [](bool value) {
                             GetSettings().showTrack = value;
                             SaveSettings();
                           });

  // If the sky is invisible, switch to the simple shader.
  BSML::Lite::CreateToggle(parent->get_transform(),
                           "Basic sky shader (if sky is invisible)",
                           s.basicSkyShader, [](bool value) {
                             GetSettings().basicSkyShader = value;
                             SaveSettings();
                             ResetSky();
                           });

  // Advanced: when the sky is drawn. Lets us find the value where the sky
  // shows and the game's own HUD is not covered.
  static const std::vector<std::pair<std::string, int>> queuePresets = {
      {"1000 (default)", 1000}, {"2000", 2000}, {"2450", 2450},
      {"2500", 2500},           {"2501", 2501}, {"2600", 2600},
      {"2900", 2900},           {"2999", 2999}, {"3000", 3000},
      {"3100", 3100}};
  static std::vector<std::string_view> queueLabels;
  queueLabels.clear();
  std::string currentQueueLabel = queuePresets[0].first;
  for (auto& preset : queuePresets) {
    queueLabels.push_back(preset.first);
    if (preset.second == s.skyQueue) currentQueueLabel = preset.first;
  }
  BSML::Lite::CreateDropdown(parent->get_transform(), "Sky draw order (advanced)",
                             currentQueueLabel, queueLabels, [](StringW value) {
                               std::string label = static_cast<std::string>(value);
                               for (auto& preset : queuePresets) {
                                 if (preset.first == label) {
                                   GetSettings().skyQueue = preset.second;
                                   SaveSettings();
                                   ApplySkyQueue();
                                 }
                               }
                             });

  // Troubleshooting files (off by default): scene dumps, camera list, status.
  BSML::Lite::CreateToggle(parent->get_transform(),
                           "Save debug files (troubleshooting)", s.debugFiles,
                           [](bool value) {
                             GetSettings().debugFiles = value;
                             SaveSettings();
                           });

  // Debug helper: writes all scene object names to the log.
  BSML::Lite::CreateUIButton(parent->get_transform(), "Log scene objects",
                             []() { DumpScenes(); });
}
}  // namespace CustomSkybox
