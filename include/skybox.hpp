#pragma once

#include <string>

namespace CustomSkybox {
enum class Scene { Menu, Song };

// Applies the selected skybox for this scene, if the mod is switched on.
void Apply(Scene scene);

// Writes all scene objects to the log (for finding object names).
void DumpScenes();

// Turns the sky to match the rotation setting (no reload needed).
void ApplyRotation();

// Changes when the sky sphere is drawn (no reload needed).
void ApplySkyQueue();

// Throws the sky sphere away and builds it again (after changing the shader).
void ResetSky();

// Loads the current image again (after the resolution was changed).
void ReloadImage();

// Hides/shows the menu environment again using the current switches.
void RefreshEnvironment();

// Saves the scene objects while the multiplayer lobby is open.
void DumpLobby();

// Called every frame during a song; saves camera info a few seconds in.
void OnSongFrame();

// Moves an animated GIF forward (called every frame by the sky sphere).
void TickGif(float deltaSeconds);

// Picks a background by file name, saves the choice and applies it.
void SelectImage(const std::string& fileName);
}  // namespace CustomSkybox
