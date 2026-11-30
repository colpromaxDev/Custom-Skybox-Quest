#include "skybox.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "UnityEngine/Camera.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/CameraClearFlags.hpp"
#include "UnityEngine/Collider.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Graphics.hpp"
#include "UnityEngine/ImageConversion.hpp"
#include "UnityEngine/Material.hpp"
#include "UnityEngine/Mesh.hpp"
#include "UnityEngine/MeshFilter.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/PrimitiveType.hpp"
#include "UnityEngine/Rect.hpp"
#include "UnityEngine/RenderSettings.hpp"
#include "UnityEngine/RenderTexture.hpp"
#include "UnityEngine/SceneManagement/Scene.hpp"
#include "UnityEngine/SceneManagement/SceneManager.hpp"
#include "UnityEngine/Shader.hpp"
#include "UnityEngine/Texture2D.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/TextureFormat.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"
#include "beatsaber-hook/shared/utils/typedefs-wrappers.hpp"
#include "animator.hpp"
#include "gif.hpp"
#include "main.hpp"
#include "settings.hpp"

namespace {
std::string loadedName;
bool panoDirty = true;
bool sphereDirty = true;
bool menuEnvHidden = false;
bool songEnvHidden = false;
// The objects we switched off, so we can switch exactly those back on.
std::vector<SafePtrUnity<UnityEngine::GameObject>> menuHiddenObjects;
std::vector<SafePtrUnity<UnityEngine::GameObject>> songHiddenObjects;

// A few lines about what the mod did last time, saved to status.txt so we can
// see which drawing method is in use without any tools.
std::string statusText;
std::string sphereShaderName;

SafePtrUnity<UnityEngine::Texture2D> currentTexture;
SafePtrUnity<UnityEngine::Material> panoramaMaterial;
SafePtrUnity<UnityEngine::GameObject> skySphere;
SafePtrUnity<UnityEngine::Material> sphereMaterial;

// ---- Animated GIF support ----
// All frames are kept as textures; the sky sphere's animator moves forward.
std::vector<SafePtrUnity<UnityEngine::Texture2D>> gifFrames;
std::vector<float> gifDelays;  // seconds per frame
size_t gifIndex = 0;
float gifTimer = 0.0f;

void ClearGif() {
  for (auto& frame : gifFrames) {
    if (frame) UnityEngine::Object::Destroy(frame.ptr());
  }
  gifFrames.clear();
  gifDelays.clear();
  gifIndex = 0;
  gifTimer = 0.0f;
}

// Puts a texture on whichever sky is in use.
void SetSkyTexture(UnityEngine::Texture2D* texture) {
  if (panoramaMaterial) panoramaMaterial->SetTexture("_MainTex", texture);
  if (sphereMaterial) sphereMaterial->SetTexture("_MainTex", texture);
}

// Reads an animated GIF; returns its first frame (or nullptr if it fails).
UnityEngine::Texture2D* LoadGif(const std::vector<uint8_t>& bytes,
                                const std::filesystem::path& file) {
  CustomSkybox::GifImage gif;
  // About 100 MB of picture data at most; longer GIFs are cut short.
  if (!CustomSkybox::DecodeGif(bytes, gif, 100u * 1024u * 1024u)) {
    PaperLogger.error("Could not decode GIF {}", file.string());
    return nullptr;
  }

  const int width = gif.width;
  const int height = gif.height;
  for (auto& frame : gif.frames) {
    auto texture = UnityEngine::Texture2D::New_ctor(
        width, height, UnityEngine::TextureFormat::RGBA32, false);
    ArrayW<uint8_t> raw(static_cast<size_t>(width) * height * 4);
    uint8_t* destination = raw.begin();
    for (int y = 0; y < height; y++) {
      // Unity wants the bottom row first.
      const uint8_t* source = frame.rgb.data() + static_cast<size_t>(y) * width * 3;
      uint8_t* row = destination + static_cast<size_t>(height - 1 - y) * width * 4;
      for (int x = 0; x < width; x++) {
        row[x * 4] = source[x * 3];
        row[x * 4 + 1] = source[x * 3 + 1];
        row[x * 4 + 2] = source[x * 3 + 2];
        row[x * 4 + 3] = 255;
      }
    }
    texture->LoadRawTextureData(raw);
    texture->Apply(false, true);
    UnityEngine::Object::DontDestroyOnLoad(texture);
    gifFrames.emplace_back(texture);
    gifDelays.push_back(std::max(0.02f, frame.delayMs / 1000.0f));
    std::vector<uint8_t>().swap(frame.rgb);  // free the memory right away
  }

  PaperLogger.info("Loaded GIF {}: {}x{}, {} frames", file.string(), width, height,
                   gifFrames.size());
  statusText += "image: GIF " + std::to_string(width) + "x" + std::to_string(height) +
                ", " + std::to_string(gifFrames.size()) + " frames\n";
  return gifFrames[0].ptr();
}

UnityEngine::Texture2D* LoadTexture(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    PaperLogger.error("Could not open {}", file.string());
    return nullptr;
  }
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                             std::istreambuf_iterator<char>());
  PaperLogger.info("Read {} bytes from {}", bytes.size(), file.string());

  // A new image: forget any animation from the previous one.
  ClearGif();
  std::string extension = file.extension().string();
  std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
  if (extension == ".gif") return LoadGif(bytes, file);


  ArrayW<uint8_t> data(bytes.size());
  std::copy(bytes.begin(), bytes.end(), data.begin());

  auto texture = UnityEngine::Texture2D::New_ctor(2, 2);
  // 'true' frees the CPU copy of the pixels, which saves a lot of memory
  // with big 4K / 8K images.
  if (!UnityEngine::ImageConversion::LoadImage(texture, data, true)) {
    PaperLogger.error("Could not decode image {}", file.string());
    return nullptr;
  }
  int fullWidth = texture->get_width();
  int fullHeight = texture->get_height();

  // Re-draw the image through a render texture into a texture WITHOUT an alpha
  // channel (so the sky is always fully opaque, even for cameras that keep
  // transparency, like the replay recorder), and shrink it if it is bigger
  // than the chosen resolution.
  auto& steps = CustomSkybox::ResolutionSteps();
  int stepIndex = std::max(0, std::min(CustomSkybox::GetSettings().resolutionIndex,
                                       static_cast<int>(steps.size()) - 1));
  int cap = steps[stepIndex].second;
  int targetHeight = std::min(fullHeight, cap);
  int targetWidth = std::max(
      2, static_cast<int>(std::lround(static_cast<double>(fullWidth) * targetHeight / fullHeight)));

  auto renderTexture = UnityEngine::RenderTexture::GetTemporary(targetWidth, targetHeight, 0);
  UnityEngine::Graphics::Blit(texture, renderTexture);
  auto previous = UnityEngine::RenderTexture::get_active();
  UnityEngine::RenderTexture::set_active(renderTexture);

  auto opaque = UnityEngine::Texture2D::New_ctor(
      targetWidth, targetHeight, UnityEngine::TextureFormat::RGB24, true);
  opaque->ReadPixels(
      UnityEngine::Rect{0.0f, 0.0f, static_cast<float>(targetWidth),
                        static_cast<float>(targetHeight)},
      0, 0);
  // Build mipmaps and free the CPU copy of the pixels.
  opaque->Apply(true, true);

  UnityEngine::RenderTexture::set_active(previous);
  UnityEngine::RenderTexture::ReleaseTemporary(renderTexture);
  UnityEngine::Object::Destroy(texture);
  texture = opaque;

  UnityEngine::Object::DontDestroyOnLoad(texture);
  PaperLogger.info("Decoded image {}x{}, using {}x{}", fullWidth, fullHeight,
                   texture->get_width(), texture->get_height());
  statusText += "image: " + std::to_string(fullWidth) + "x" + std::to_string(fullHeight) +
                " -> using " + std::to_string(texture->get_width()) + "x" +
                std::to_string(texture->get_height()) + " (" + steps[stepIndex].first + ")\n";
  return texture;
}

int songFrames = 0;

// Writes every camera in the game (name, what it draws, background) to
// Mods/CustomSkybox/cameras.txt. Extra cameras, such as the ones replay
// renderers create, may draw the sky differently.
void DumpCamerasNow() {
  std::string text;
  int count = UnityEngine::Camera::get_allCamerasCount();
  ArrayW<UnityEngine::Camera*> cameras(count);
  UnityEngine::Camera::GetAllCameras(cameras);
  for (int i = 0; i < count; i++) {
    auto camera = cameras[i];
    if (!camera) continue;
    auto color = camera->get_backgroundColor();
    text += static_cast<std::string>(camera->get_name());
    text += " | enabled=" + std::string(camera->get_enabled() ? "yes" : "no");
    text += " | depth=" + std::to_string(camera->get_depth());
    text += " | cullingMask=" + fmt::format("{:#x}", camera->get_cullingMask());
    text += " | clearFlags=" + std::to_string(static_cast<int>(camera->get_clearFlags()));
    text += " | near=" + fmt::format("{:.2f}", camera->get_nearClipPlane());
    text += " | far=" + fmt::format("{:.2f}", camera->get_farClipPlane());
    text += " | fov=" + fmt::format("{:.1f}", camera->get_fieldOfView());
    text += " | hdr=" + std::string(camera->get_allowHDR() ? "yes" : "no");
    text += " | stereoEye=" + std::to_string(static_cast<int>(camera->get_stereoTargetEye()));
    text += " | renderTexture=" + std::string(camera->get_targetTexture() ? "yes" : "no");
    text += " | background=" + fmt::format("({:.2f},{:.2f},{:.2f},{:.2f})", color.r, color.g, color.b, color.a);
    text += "\n";
  }
  if (skySphere) {
    text += "sky sphere layer: " + std::to_string(skySphere->get_layer()) +
            ", active=" + std::string(skySphere->get_activeInHierarchy() ? "yes" : "no") +
            ", scale=" + fmt::format("{:.0f}", skySphere->get_transform()->get_localScale().y) + "\n";
  }
  std::ofstream out(
      "/sdcard/ModData/com.beatgames.beatsaber/Mods/CustomSkybox/cameras.txt");
  out << text;
  PaperLogger.info("Saved cameras.txt");
}

// The picture's real middle is 87 degrees from the engine's zero, so the
// slider's 0 is mapped to 87.
constexpr float kCenterOffset = 87.0f;

// Turns the sky left/right by the rotation setting (0 = centered).
void ApplyRotationNow() {
  float degrees = static_cast<float>(CustomSkybox::GetSettings().rotation) + kCenterOffset;
  degrees = std::fmod(degrees, 360.0f);
  if (degrees < 0) degrees += 360.0f;
  if (panoramaMaterial) {
    panoramaMaterial->SetFloat("_Rotation", degrees);
  }
  if (skySphere) {
    skySphere->get_transform()->set_eulerAngles(
        UnityEngine::Vector3{0.0f, degrees, 0.0f});
  }
}

// Way 1: the real skybox (needs the game to contain the shader).
bool ApplyPanorama(UnityEngine::Texture2D* texture) {
  auto shader = UnityEngine::Shader::Find("Skybox/Panoramic");
  if (!shader) {
    PaperLogger.info("Shader 'Skybox/Panoramic' not in the game, using sphere");
    statusText += "panorama shader: missing\n";
    return false;
  }
  if (!panoramaMaterial || panoDirty) {
    auto material = UnityEngine::Material::New_ctor(shader);
    material->SetTexture("_MainTex", texture);
    UnityEngine::Object::DontDestroyOnLoad(material);
    panoramaMaterial = material;
    panoDirty = false;
  }
  ApplyRotationNow();
  UnityEngine::RenderSettings::set_skybox(panoramaMaterial.ptr());
  auto cam = UnityEngine::Camera::get_main();
  if (cam) cam->set_clearFlags(UnityEngine::CameraClearFlags::Skybox);
  PaperLogger.info("Applied image as a real skybox");
  statusText += "method: real skybox (panorama shader)\n";
  return true;
}

// When the sky sphere is drawn. The opaque shader writes depth, so it can be
// drawn first (1000) and the game's HUD always ends up on top. The simple
// see-through shader cannot write depth, so it has to be drawn late.
int EffectiveSkyQueue() {
  int queue = CustomSkybox::GetSettings().skyQueue;
  if (sphereShaderName != "Unlit/Texture" && queue < 2501) queue = 2501;
  return queue;
}

// The sky sphere has a radius of 1000. The scale is its diameter (the built-in
// sphere has a radius of 0.5), so 2000 means a radius of 1000.
void ApplySphereSize() {
  if (!skySphere) return;
  skySphere->get_transform()->set_localScale(UnityEngine::Vector3{-2000.0f, 2000.0f, 2000.0f});
}

// Way 2: a huge sphere around the player with the image on it.
bool ApplySphere(UnityEngine::Texture2D* texture) {
  if (!skySphere) {
    UnityEngine::Shader* shader = nullptr;
    // Normally "Unlit/Texture" first: it is opaque and writes depth, so the
    // game's own HUD (combo, score, multiplier) always draws on top of the sky.
    // "Basic" puts the simple see-through shader first instead.
    std::vector<const char*> shaderNames =
        CustomSkybox::GetSettings().basicSkyShader
            ? std::vector<const char*>{"Sprites/Default", "Unlit/Texture", "UI/Default"}
            : std::vector<const char*>{"Unlit/Texture", "Sprites/Default", "UI/Default"};
    for (auto name : shaderNames) {
      shader = UnityEngine::Shader::Find(name);
      if (shader) {
        PaperLogger.info("Sky sphere shader: {}", name);
        sphereShaderName = name;
        break;
      }
    }
    if (!shader) {
      PaperLogger.error("No usable shader found for the sky sphere");
      return false;
    }
    auto go = UnityEngine::GameObject::CreatePrimitive(
        UnityEngine::PrimitiveType::Sphere);
    go->set_name("CustomSkyboxSphere");
    // Make the sphere visible from both sides: add a flipped copy of every
    // triangle. Some cameras (like the replay recorder's) draw with flipped
    // culling, and a one-sided sphere would vanish for them.
    auto filter = go->GetComponent<UnityEngine::MeshFilter*>();
    if (filter) {
      auto mesh = filter->get_mesh();
      ArrayW<int> original = mesh->get_triangles();
      int count = static_cast<int>(original.size());
      ArrayW<int> both(count * 2);
      for (int i = 0; i < count; i++) both[i] = original[i];
      for (int i = 0; i + 2 < count; i += 3) {
        both[count + i] = original[i];
        both[count + i + 1] = original[i + 2];
        both[count + i + 2] = original[i + 1];
      }
      mesh->set_triangles(both);
    }
    // Remove the collider so the sphere never blocks the menu pointer.
    auto collider = go->GetComponent<UnityEngine::Collider*>();
    if (collider) UnityEngine::Object::Destroy(collider);
    // Negative x scale turns the image the right way round from inside.
    // The sphere has a radius of 1000. Objects farther away than the sphere
    // are hidden behind it, and some environments have big far-away parts
    // (like the BTS logo), so it has to be large.
    go->get_transform()->set_localScale(UnityEngine::Vector3{-2000.0f, 2000.0f, 2000.0f});
    auto material = UnityEngine::Material::New_ctor(shader);
    material->set_renderQueue(EffectiveSkyQueue());
    go->GetComponent<UnityEngine::MeshRenderer*>()->set_material(material);
    // Moves animated GIFs forward every frame.
    go->AddComponent<CustomSkybox::SkyAnimator*>();
    UnityEngine::Object::DontDestroyOnLoad(go);
    skySphere = go;
    sphereMaterial = material;
    sphereDirty = true;
  }
  sphereMaterial->set_renderQueue(EffectiveSkyQueue());
  ApplySphereSize();
  if (sphereDirty) {
    sphereMaterial->SetTexture("_MainTex", texture);
    sphereDirty = false;
  }
  ApplyRotationNow();
  skySphere->SetActive(true);
  PaperLogger.info("Applied image on the sky sphere");
  statusText += "method: sky sphere\n";
  statusText += "sphere shader: " + sphereShaderName + "\n";
  statusText += "sphere draw order: " +
                std::to_string(EffectiveSkyQueue()) + "\n";
  return true;
}

void SetSphereActive(bool active) {
  if (skySphere) skySphere->SetActive(active);
}

// Everything the dump prints is also collected here and saved to a file,
// so it can be opened in File Explorer without any tools.
std::string dumpText;

void Emit(const std::string& line) {
  PaperLogger.info("{}", line);
  dumpText += line + "\n";
}

// Logs an object and its children (a few levels deep).
void LogTree(UnityEngine::Transform* t, int depth, int maxDepth) {
  if (!t) return;
  auto go = t->get_gameObject();
  std::string indent(depth * 2 + 3, ' ');
  Emit(indent + static_cast<std::string>(go->get_name()) +
       (go->get_activeInHierarchy() ? " [on]" : " [off]"));
  if (depth >= maxDepth) return;
  int n = t->get_childCount();
  for (int i = 0; i < n; i++) LogTree(t->GetChild(i), depth + 1, maxDepth);
}

// Writes every loaded scene and its objects to the log and to
// Mods/CustomSkybox/scene_dump.txt, so we can find the right object names.
void LogSceneObjects(const char* fileName = "scene_dump.txt") {
  dumpText.clear();
  int count = UnityEngine::SceneManagement::SceneManager::get_sceneCount();
  for (int i = 0; i < count; i++) {
    auto scene = UnityEngine::SceneManagement::SceneManager::GetSceneAt(i);
    Emit("Scene: " + static_cast<std::string>(scene.get_name()));
    for (auto root : scene.GetRootGameObjects()) {
      LogTree(root->get_transform(), 0, 4);
    }
  }
  std::string path =
      std::string("/sdcard/ModData/com.beatgames.beatsaber/Mods/CustomSkybox/") + fileName;
  std::ofstream out(path);
  out << dumpText;
  PaperLogger.info("Saved {}", path);
}

// True while hiding the MENU environment: there the Beat Saber logo and the
// anniversary fireworks are kept. In songs they are not, because DLC
// environments have their own logos (for example Interscope) that should hide.
bool keepMenuExtras = false;

// True while hiding the SONG environment with the "track" switch on: the
// track (lane floor and its reflection) is kept.
bool keepTrack = false;

// Parts of the environment that must never be hidden:
// the player platform (the glowing floor) and the HUD (combo, score, energy),
// plus, in the menu only, the logo and the fireworks.
bool NameIsKept(UnityEngine::Transform* t) {
  std::string name = static_cast<std::string>(t->get_gameObject()->get_name());
  std::transform(name.begin(), name.end(), name.begin(), ::tolower);
  if (keepMenuExtras && (name.find("logo") != std::string::npos ||
                         name.find("firework") != std::string::npos)) {
    return true;
  }
  if (keepTrack && (name.find("trackmirror") != std::string::npos ||
                    name.find("trackconstruction") != std::string::npos ||
                    name == "construction" || name == "floor")) {
    return true;
  }
  return name.find("playersplace") != std::string::npos ||  // the floor you stand on
         name.find("hud") != std::string::npos;             // combo, score, energy
}

// True if this object, or anything inside it, must be kept.
bool SubtreeHasKept(UnityEngine::Transform* t) {
  if (NameIsKept(t)) return true;
  int n = t->get_childCount();
  for (int i = 0; i < n; i++) {
    if (SubtreeHasKept(t->GetChild(i))) return true;
  }
  return false;
}

// Switches off everything under 't' except the kept parts (and the objects
// that contain them).
void HideExcept(UnityEngine::Transform* t,
                std::vector<SafePtrUnity<UnityEngine::GameObject>>& out) {
  int n = t->get_childCount();
  for (int i = 0; i < n; i++) {
    auto child = t->GetChild(i);
    if (NameIsKept(child)) continue;
    if (SubtreeHasKept(child)) {
      HideExcept(child, out);
      continue;
    }
    UnityEngine::GameObject* go = child->get_gameObject();
    if (go->get_activeSelf()) {
      go->SetActive(false);
      out.emplace_back(go);
    }
  }
}

// True for the glowing rings the game spawns as separate top-level objects,
// for example "SmallTrackLaneRing(Clone)", "ConeRing(Clone)" or
// "ConeRingBig(Clone)" or "SkrillexTrackRing1(Clone)" (name already in lower case).
bool IsRingClone(std::string name) {
  size_t clone = name.find("(clone)");
  if (clone == std::string::npos) return false;  // only spawned copies
  name = name.substr(0, clone);
  // "SkrillexTrackRing1" and "SkrillexTrackRing2" end in a number.
  while (!name.empty() && name.back() >= '0' && name.back() <= '9') name.pop_back();

  auto endsWith = [&](const std::string& suffix) {
    return name.size() >= suffix.size() &&
           name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
  };
  return name.find("lanering") != std::string::npos ||
         name.find("conering") != std::string::npos ||
         name.find("trackring") != std::string::npos || endsWith("ring") ||
         endsWith("ringbig") || endsWith("ringsmall");
}

// Hides the song environment. That is:
//  - everything inside scenes whose name contains "Environment" (not "Menu"),
//  - the track rings (the big glowing frames), which the game creates as
//    separate top-level objects in the gameplay scene.
// Returns true if anything was found.
bool HideSongEnvironmentScenes(
    std::vector<SafePtrUnity<UnityEngine::GameObject>>& out) {
  bool found = false;
  int count = UnityEngine::SceneManagement::SceneManager::get_sceneCount();
  for (int i = 0; i < count; i++) {
    auto scene = UnityEngine::SceneManagement::SceneManager::GetSceneAt(i);
    std::string sceneName = static_cast<std::string>(scene.get_name());
    std::transform(sceneName.begin(), sceneName.end(), sceneName.begin(), ::tolower);
    bool isEnvironment = sceneName.find("environment") != std::string::npos &&
                         sceneName.find("menu") == std::string::npos;

    for (auto root : scene.GetRootGameObjects()) {
      std::string rootName = static_cast<std::string>(root->get_name());
      std::transform(rootName.begin(), rootName.end(), rootName.begin(), ::tolower);

      if (IsRingClone(rootName)) {
        UnityEngine::GameObject* ring = root;
        if (ring->get_activeSelf()) {
          ring->SetActive(false);
          out.emplace_back(ring);
        }
        found = true;
      } else if (isEnvironment) {
        if (SubtreeHasKept(root->get_transform())) {
          // Contains the HUD / floor / logo: hide everything inside except those.
          HideExcept(root->get_transform(), out);
        } else {
          // Nothing to keep inside: switch the whole root off. Some DLC
          // environments put parts straight on the root objects.
          UnityEngine::GameObject* rootObject = root;
          if (rootObject->get_activeSelf()) {
            rootObject->SetActive(false);
            out.emplace_back(rootObject);
          }
        }
        found = true;
      }
    }
  }
  return found;
}

// True while the multiplayer lobby itself is open (its controller is active).
bool LobbyIsOpen() {
  auto controller = UnityEngine::GameObject::Find("MultiplayerLobbyController");
  if (!controller) return false;
  return true;
}

bool lobbyFloorShownByUs = false;

// Shows (or hides again) the multiplayer lobby's floor in the main menu.
// The lobby environment is normally switched off outside the lobby. We only
// ever switch it on in the main menu and never touch it while the lobby is
// open, so the real lobby keeps working.
void UpdateLobbyFloor(bool show) {
  if (LobbyIsOpen()) return;

  auto manager = UnityEngine::GameObject::Find("MenuEnvironmentManager");
  if (!manager) return;
  auto child = manager->get_transform()->Find("MultiplayerLobbyEnvironment");
  if (!child) return;
  UnityEngine::GameObject* lobbyEnvironment = child->get_gameObject();

  if (show) {
    if (!lobbyEnvironment->get_activeSelf()) {
      lobbyEnvironment->SetActive(true);
      lobbyFloorShownByUs = true;
    }
  } else if (lobbyFloorShownByUs) {
    lobbyEnvironment->SetActive(false);
    lobbyFloorShownByUs = false;
  }
}

// Hides (or shows again) the environment of the given scene. The logo and
// the fireworks are left alone.
void UpdateEnvironment(CustomSkybox::Scene scene, bool hide) {
  bool menu = scene == CustomSkybox::Scene::Menu;
  bool& wasHidden = menu ? menuEnvHidden : songEnvHidden;
  auto& hiddenObjects = menu ? menuHiddenObjects : songHiddenObjects;

  if (!hide) {
    // Switch back on exactly the objects we switched off.
    for (auto& obj : hiddenObjects) {
      if (obj) obj->SetActive(true);
    }
    hiddenObjects.clear();
    wasHidden = false;
    if (menu) UpdateLobbyFloor(false);
    return;
  }

  keepMenuExtras = menu;
  keepTrack = !menu && CustomSkybox::GetSettings().showTrack;
  if (!menu && HideSongEnvironmentScenes(hiddenObjects)) {
    wasHidden = true;
    return;
  }

  const char* name = menu ? "DefaultMenuEnvironment" : "Environment";
  auto root = UnityEngine::GameObject::Find(name);
  if (!root) {
    PaperLogger.info("Environment object '{}' not found", name);
    if (CustomSkybox::GetSettings().debugFiles) LogSceneObjects();
    wasHidden = false;
    return;
  }
  HideExcept(root->get_transform(), hiddenObjects);
  wasHidden = true;
  if (menu) UpdateLobbyFloor(CustomSkybox::GetSettings().showMenuFloor);
}
}  // namespace

namespace CustomSkybox {
static void ApplyScene(Scene scene) {
  auto& s = GetSettings();
  bool menu = scene == Scene::Menu;

  PaperLogger.info("Apply called for {} (enabled={})", menu ? "menu" : "song",
                   s.enabled);

  auto files = ListImages();
  if (files.empty() && s.enabled) {
    // Nothing to show means the skybox is forced off.
    PaperLogger.info("No images found, switching the skybox off");
    s.enabled = false;
    SaveSettings();
  }

  bool sceneOn = s.enabled && (menu ? s.applyInMenu : s.applyInSong);
  if (!sceneOn) {
    UpdateEnvironment(scene, false);  // put the environment back if needed
    SetSphereActive(false);
    return;
  }

  // The background chosen in the menu (or the first one if none is chosen).
  std::filesystem::path chosen = files[0];
  for (auto& f : files) {
    if (f.filename().string() == s.selectedImage) {
      chosen = f;
      break;
    }
  }
  std::string chosenName = chosen.filename().string();

  if (!currentTexture || loadedName != chosenName) {
    currentTexture = LoadTexture(chosen);
    loadedName = chosenName;
    panoDirty = true;
    sphereDirty = true;
  }
  if (!currentTexture) {
    UpdateEnvironment(scene, false);
    return;
  }

  bool ok = ApplyPanorama(currentTexture.ptr());
  if (ok) {
    SetSphereActive(false);
  } else {
    ok = ApplySphere(currentTexture.ptr());
  }
  if (!ok) {
    UpdateEnvironment(scene, false);
    return;
  }

  // Only hide the environment once the sky is really in place.
  UpdateEnvironment(scene, menu ? s.hideInMenu : s.hideInSong);
}

// Applies the sky, and after a song starts saves what is still switched on
// (Mods/CustomSkybox/scene_dump_song.txt) so leftovers can be found.
void DumpLobby() {
  if (GetSettings().debugFiles) LogSceneObjects("scene_dump_lobby.txt");
}

void OnSongFrame() {
  if (!GetSettings().debugFiles) return;
  if (++songFrames == 300) DumpCamerasNow();
}

void Apply(Scene scene) {
  if (scene == Scene::Song) songFrames = 0;
  statusText = std::string("scene: ") + (scene == Scene::Menu ? "menu" : "song") + "\n";
  ApplyScene(scene);

  if (GetSettings().debugFiles) {
    std::ofstream status(
        "/sdcard/ModData/com.beatgames.beatsaber/Mods/CustomSkybox/status.txt");
    status << statusText;

    if (scene == Scene::Song) LogSceneObjects("scene_dump_song.txt");
  }
}

void TickGif(float deltaSeconds) {
  if (gifFrames.size() < 2) return;
  gifTimer += deltaSeconds;
  bool changed = false;
  // Move on as many frames as the elapsed time covers (at most one lap).
  for (size_t guard = 0; guard < gifFrames.size() && gifTimer >= gifDelays[gifIndex];
       guard++) {
    gifTimer -= gifDelays[gifIndex];
    gifIndex = (gifIndex + 1) % gifFrames.size();
    changed = true;
  }
  if (gifTimer > 1.0f) gifTimer = 0.0f;  // a long pause: do not catch up
  if (changed && gifFrames[gifIndex]) SetSkyTexture(gifFrames[gifIndex].ptr());
}

void ApplyRotation() { ApplyRotationNow(); }

void RefreshEnvironment() {
  UpdateEnvironment(Scene::Menu, false);  // bring everything back first
  Apply(Scene::Menu);                     // then hide again with the new rules
}

void ReloadImage() {
  if (currentTexture) UnityEngine::Object::Destroy(currentTexture.ptr());
  currentTexture = static_cast<UnityEngine::Texture2D*>(nullptr);
  loadedName.clear();
  panoDirty = true;
  sphereDirty = true;
  Apply(Scene::Menu);
}

void ResetSky() {
  if (skySphere) UnityEngine::Object::Destroy(skySphere.ptr());
  skySphere = static_cast<UnityEngine::GameObject*>(nullptr);
  sphereMaterial = static_cast<UnityEngine::Material*>(nullptr);
  sphereDirty = true;
  Apply(Scene::Menu);
}

void ApplySkyQueue() {
  if (sphereMaterial) {
    sphereMaterial->set_renderQueue(EffectiveSkyQueue());
  }
}

void DumpScenes() { LogSceneObjects(); }

void SelectImage(const std::string& fileName) {
  GetSettings().selectedImage = fileName;
  SaveSettings();
  Apply(Scene::Menu);
}
}  // namespace CustomSkybox
