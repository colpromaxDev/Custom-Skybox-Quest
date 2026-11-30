#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace CustomSkybox {
struct Settings {
  bool enabled = false;       // master switch for the custom skybox
  bool applyInMenu = true;    // use the skybox in the main menu
  bool applyInSong = true;    // use the skybox during songs
  bool hideInMenu = false;    // hide the menu environment
  bool hideInSong = false;    // hide the song environment
  bool showTrack = false;     // keep the track while the song environment is hidden
  bool showMenuFloor = false; // keep the menu floor while the menu environment is hidden
  std::string selectedImage;  // file name of the chosen background
  bool basicSkyShader = false;  // use the simple sky shader (if the sky is invisible)
  bool debugFiles = false;     // save troubleshooting files (dumps, status, cameras)
  int skyQueue = 1000;        // when the sky sphere is drawn (advanced)
  int resolutionIndex = 2;    // max image resolution step (2 = 1080p)
  int rotation = 0;           // turn the image left/right, -180..180 (0 = centered)
};

// The resolution steps for the arrow buttons. "p" = image height in pixels,
// "K" = image width in thousands of pixels (4K = 4096 wide, 2048 high).
inline const std::vector<std::pair<std::string, int>>& ResolutionSteps() {
  static const std::vector<std::pair<std::string, int>> steps = {
      {"480p", 480},   {"720p", 720},   {"1080p", 1080}, {"1440p", 1440},
      {"4K", 2048},    {"6K", 3072},    {"8K", 4096},    {"12K", 6144}};
  return steps;
}

Settings& GetSettings();
void LoadSettings();
void SaveSettings();

// All .png / .jpg images found in the skybox folders (sorted).
std::vector<std::filesystem::path> ListImages();

// True when at least one usable image exists.
bool HasImages();
}  // namespace CustomSkybox
