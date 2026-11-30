#pragma once

// Tells the modloader which mod this is, plus its version etc.
#include "scotland2/shared/modloader.h"

// beatsaber-hook: calling game functions, hooking methods, config files.
#include "beatsaber-hook/shared/config/config-utils.hpp"
#include "beatsaber-hook/shared/utils/hooking.hpp"
#include "beatsaber-hook/shared/utils/il2cpp-functions.hpp"
#include "beatsaber-hook/shared/utils/il2cpp-utils.hpp"
#include "beatsaber-hook/shared/utils/logging.hpp"

// Newer logger (replaces the old "paper" package).
#include "paper2_scotland2/shared/logger.hpp"

// Marks the functions the modloader looks for (setup / late_load).
#ifndef MOD_EXTERN_FUNC
#define MOD_EXTERN_FUNC extern "C" __attribute__((visibility("default")))
#endif

// Defined in main.cpp so other files can read config and log.
Configuration& getConfig();

constexpr auto PaperLogger = Paper::ConstLoggerContext(MOD_ID);
