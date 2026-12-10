/*
 * GameHub Native Mod Runtime Adapter for Enhanced Native Trainer
 * GPL-2.0 (see LICENSE.md)
 */

#pragma once

#include <string>
#include <windows.h>
#include "gh_mod_api.h"

namespace gh_ent {

void SetDllModuleHandle(HMODULE hModule);
HMODULE GetDllModuleHandle();

const std::string& GetModDir();
const std::string& GetUserdataDir();
std::string GetGameDir();

void Log(GhLogLevel level, const char* message);
bool IsShuttingDown();

} // namespace gh_ent
