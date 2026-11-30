#include "settings.hpp"

#include <algorithm>
#include <fstream>
#include <string>

#include "main.hpp"

namespace {
// Same folder name the "Custom Backgrounds" Quest mod uses, so images
// from that mod work here too.
const std::filesystem::path kBackgroundsDir =
    "/sdcard/ModData/com.beatgames.beatsaber/Mods/CustomBackgrounds";
// This mod's own folder (also holds settings.txt).
const std::filesystem::path kSkyboxDir =
    "/sdcard/ModData/com.beatgames.beatsaber/Mods/CustomSkybox";
const std::filesystem::path kFile = kSkyboxDir / "settings.txt";

void AddImages(const std::filesystem::path& dir,
               std::vector<std::filesystem::path>& out) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  for (auto& entry : std::filesystem::directory_iterator(dir, ec)) {
    if (!entry.is_regular_file()) continue;
    std::string ext = entry.path().extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".gif") {
      out.push_back(entry.path());
    }
  }
}
}  // namespace

namespace CustomSkybox {
Settings& GetSettings() {
  static Settings settings;
  return settings;
}

std::vector<std::filesystem::path> ListImages() {
  std::vector<std::filesystem::path> files;
  AddImages(kBackgroundsDir, files);
  AddImages(kSkyboxDir, files);
  std::sort(files.begin(), files.end());
  return files;
}

bool HasImages() { return !ListImages().empty(); }

void LoadSettings() {
  auto& s = GetSettings();
  std::ifstream in(kFile);
  std::string line;
  int fileVersion = 1;
  while (std::getline(in, line)) {
    auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = line.substr(0, eq);
    std::string text = line.substr(eq + 1);
    bool value = text == "1";
    if (key == "enabled") s.enabled = value;
    if (key == "applyInMenu") s.applyInMenu = value;
    if (key == "applyInSong") s.applyInSong = value;
    if (key == "hideInMenu") s.hideInMenu = value;
    if (key == "hideInSong") s.hideInSong = value;
    if (key == "showMenuFloor") s.showMenuFloor = value;
    if (key == "showTrack") s.showTrack = value;
    if (key == "version") {
      try {
        fileVersion = std::stoi(text);
      } catch (...) {
      }
    }
    if (key == "selected") s.selectedImage = text;
    if (key == "resolution") {
      try {
        s.resolutionIndex = std::stoi(text);
      } catch (...) {
        s.resolutionIndex = 2;
      }
    }
    if (key == "debugFiles") s.debugFiles = value;
    if (key == "basicSkyShader") s.basicSkyShader = value;
    if (key == "skyQueue") {
      try {
        s.skyQueue = std::stoi(text);
      } catch (...) {
        s.skyQueue = 1000;
      }
    }
    if (key == "rotation") {
      try {
        s.rotation = std::stoi(text);
      } catch (...) {
        s.rotation = 0;
      }
    }
  }
  s.resolutionIndex = std::max(0, std::min(s.resolutionIndex,
                                             static_cast<int>(ResolutionSteps().size()) - 1));

  // Older files stored the rotation before 0 meant "centered": start fresh.
  if (fileVersion < 2) s.rotation = 0;
  // The sky is now drawn first (1000): drop the old saved draw order.
  if (fileVersion < 3) s.skyQueue = 1000;

  // Troubleshooting files are only kept while "Save debug files" is on.
  if (!s.debugFiles) {
    std::error_code removeError;
    for (const char* name : {"scene_dump.txt", "scene_dump_song.txt", "scene_dump_lobby.txt",
                             "cameras.txt", "status.txt"}) {
      std::filesystem::remove(kSkyboxDir / name, removeError);
    }
  }

  // The skybox can never be on when there is nothing to show.
  if (s.enabled && !HasImages()) s.enabled = false;
}

void SaveSettings() {
  auto& s = GetSettings();
  std::error_code ec;
  std::filesystem::create_directories(kSkyboxDir, ec);
  std::ofstream out(kFile);
  out << "version=3\n";
  out << "enabled=" << (s.enabled ? 1 : 0) << "\n";
  out << "applyInMenu=" << (s.applyInMenu ? 1 : 0) << "\n";
  out << "applyInSong=" << (s.applyInSong ? 1 : 0) << "\n";
  out << "hideInMenu=" << (s.hideInMenu ? 1 : 0) << "\n";
  out << "hideInSong=" << (s.hideInSong ? 1 : 0) << "\n";
  out << "showMenuFloor=" << (s.showMenuFloor ? 1 : 0) << "\n";
  out << "showTrack=" << (s.showTrack ? 1 : 0) << "\n";
  out << "selected=" << s.selectedImage << "\n";
  out << "rotation=" << s.rotation << "\n";
  out << "resolution=" << s.resolutionIndex << "\n";
  out << "debugFiles=" << (s.debugFiles ? 1 : 0) << "\n";
  out << "basicSkyShader=" << (s.basicSkyShader ? 1 : 0) << "\n";
  out << "skyQueue=" << s.skyQueue << "\n";
}
}  // namespace CustomSkybox
