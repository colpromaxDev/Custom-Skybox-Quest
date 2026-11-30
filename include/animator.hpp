#pragma once

#include "UnityEngine/MonoBehaviour.hpp"
#include "custom-types/shared/macros.hpp"

// Sits on the sky sphere and, every frame, moves an animated GIF forward.
DECLARE_CLASS_CODEGEN(CustomSkybox, SkyAnimator, UnityEngine::MonoBehaviour) {
  DECLARE_INSTANCE_METHOD(void, Update);
};
