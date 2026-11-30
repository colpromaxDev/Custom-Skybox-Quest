#include "animator.hpp"

#include "UnityEngine/Time.hpp"
#include "skybox.hpp"

DEFINE_TYPE(CustomSkybox, SkyAnimator);

void CustomSkybox::SkyAnimator::Update() {
  CustomSkybox::TickGif(UnityEngine::Time::get_unscaledDeltaTime());
}
