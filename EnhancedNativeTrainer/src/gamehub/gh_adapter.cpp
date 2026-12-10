/*
 * GameHub Native Mod Runtime Adapter for Enhanced Native Trainer
 *
 * Implements the standard GameHub Native Mod ABI (`gh_mod_init` / `gh_mod_shutdown`)
 * and routes all GTA V script fiber, native invocation, global access, world pool,
 * keyboard input, and overlay render calls exclusively through `GhHostApi` services.
 *
 * GPL-2.0 (see LICENSE.md)
 */

#include "gh_adapter.h"

#include "../../inc/main.h"
#include "../features/script.h"
#include "../io/keyboard.h"
#include "../utils.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

constexpr size_t kMaxCallbacks = 16;

const GhHostApi* g_host = nullptr;
const GhScriptFiberService* g_scriptFiber = nullptr;
const GhInputService* g_input = nullptr;
const GhRenderService* g_render = nullptr;

HMODULE g_dllModule = nullptr;
HMODULE g_registeredModule = nullptr;
std::string g_modDir;
std::string g_userdataDir;

bool g_initialized = false;
volatile LONG g_shuttingDown = 0;

SRWLOCK g_cbLock = SRWLOCK_INIT;
KeyboardHandler g_keyHandlers[kMaxCallbacks] = {};
size_t g_keyHandlerCount = 0;
bool g_keyDispatcherRegistered = false;

PresentCallback g_presentCallbacks[kMaxCallbacks] = {};
size_t g_presentCallbackCount = 0;
bool g_presentDispatcherRegistered = false;

// Fallback zeroed return slot so nativeCall() never returns nullptr to invoke<R>().
thread_local uint64_t g_zeroNativeReturn[4] = { 0, 0, 0, 0 };

void GH_CALL GhKeyDispatcher(
    uint32_t key,
    uint16_t repeats,
    uint8_t scan_code,
    int32_t is_extended,
    int32_t is_with_alt,
    int32_t was_down_before,
    int32_t is_up_now
) {
    KeyboardHandler snapshot[kMaxCallbacks];
    size_t count = 0;

    AcquireSRWLockShared(&g_cbLock);
    count = g_keyHandlerCount;
    for (size_t i = 0; i < count; ++i) {
        snapshot[i] = g_keyHandlers[i];
    }
    ReleaseSRWLockShared(&g_cbLock);

    for (size_t i = 0; i < count; ++i) {
        if (snapshot[i]) {
            snapshot[i](
                static_cast<DWORD>(key),
                static_cast<WORD>(repeats),
                static_cast<BYTE>(scan_code),
                static_cast<BOOL>(is_extended),
                static_cast<BOOL>(is_with_alt),
                static_cast<BOOL>(was_down_before),
                static_cast<BOOL>(is_up_now)
            );
        }
    }
}

void GH_CALL GhPresentDispatcher(void* swapchain_or_device) {
    PresentCallback snapshot[kMaxCallbacks];
    size_t count = 0;

    AcquireSRWLockShared(&g_cbLock);
    count = g_presentCallbackCount;
    for (size_t i = 0; i < count; ++i) {
        snapshot[i] = g_presentCallbacks[i];
    }
    ReleaseSRWLockShared(&g_cbLock);

    for (size_t i = 0; i < count; ++i) {
        if (snapshot[i]) {
            snapshot[i](swapchain_or_device);
        }
    }
}

eGameVersion MapBuildNumberToGameVersion(int32_t build) {
    // Values below 300 are already ScriptHookV-style eGameVersion enum indices.
    if (build >= 0 && build < static_cast<int32_t>(VER_SIZE)) {
        return static_cast<eGameVersion>(build);
    }

    struct BuildEntry {
        int32_t minBuild;
        eGameVersion ver;
    };

    static const BuildEntry kTable[] = {
        { 3788, VER_1_0_3788_0 },
        { 3751, VER_1_0_3751_0 },
        { 3717, VER_1_0_3717_0 },
        { 3586, VER_1_0_3586_0 },
        { 3570, VER_1_0_3570_0 },
        { 3521, VER_1_0_3521_0 },
        { 3504, VER_1_0_3504_0 },
        { 3442, VER_1_0_3442_0 },
        { 3411, VER_1_0_3411_0 },
        { 3407, VER_1_0_3407_0 },
        { 3351, VER_1_0_3351_0 },
        { 3337, VER_1_0_3337_0 },
        { 3323, VER_1_0_3323_0 },
        { 3274, VER_1_0_3274_0 },
        { 3258, VER_1_0_3258_0 },
        { 3179, VER_1_0_3179_0 },
        { 3095, VER_1_0_3095_0_STEAM },
        { 2944, VER_1_0_2944_0_STEAM },
        { 2802, VER_1_0_2802_0_STEAM },
        { 2372, VER_1_0_2372_0_STEAM },
        { 2245, VER_1_0_2245_0_STEAM },
        { 2189, VER_1_0_2189_0_STEAM },
        { 2060, VER_1_0_2060_1_STEAM },
        { 1868, VER_1_0_1868_1_STEAM },
        { 1737, VER_1_0_1737_0_STEAM },
        { 1734, VER_1_0_1734_0_STEAM },
        { 1604, VER_1_0_1604_1_STEAM },
        { 1493, VER_1_0_1493_1_STEAM },
        { 1365, VER_1_0_1365_1_STEAM },
        { 1290, VER_1_0_1290_1_STEAM },
        { 1180, VER_1_0_1180_2_STEAM },
        { 1103, VER_1_0_1103_2_STEAM },
        { 1032, VER_1_0_1032_1_STEAM },
        { 1011, VER_1_0_1011_1_STEAM },
        { 944,  VER_1_0_944_2_STEAM },
        { 877,  VER_1_0_877_1_STEAM },
        { 791,  VER_1_0_791_2_STEAM },
        { 757,  VER_1_0_757_4_STEAM },
        { 678,  VER_1_0_678_1_STEAM },
        { 617,  VER_1_0_617_1_STEAM },
        { 573,  VER_1_0_573_1_STEAM },
        { 505,  VER_1_0_505_2_STEAM },
        { 463,  VER_1_0_463_1_STEAM },
        { 393,  VER_1_0_393_4_STEAM },
        { 372,  VER_1_0_372_2_STEAM },
        { 350,  VER_1_0_350_1_STEAM },
        { 335,  VER_1_0_335_2_STEAM },
    };

    for (const auto& entry : kTable) {
        if (build >= entry.minBuild) {
            return entry.ver;
        }
    }
    return VER_UNK;
}

int32_t ParseBuildFromVersionString(const char* versionStr) {
    if (!versionStr || !*versionStr) {
        return -1;
    }
    // Parse "1.0.<build>.<rev>" -> <build>
    unsigned int major = 0, minor = 0, build = 0;
    if (std::sscanf(versionStr, "%u.%u.%u", &major, &minor, &build) == 3 && build >= 300) {
        return static_cast<int32_t>(build);
    }
    char* end = nullptr;
    long val = std::strtol(versionStr, &end, 10);
    if (end != versionStr && val >= 300) {
        return static_cast<int32_t>(val);
    }
    return -1;
}

} // namespace

namespace gh_ent {

void SetDllModuleHandle(HMODULE hModule) {
    g_dllModule = hModule;
}

HMODULE GetDllModuleHandle() {
    if (g_dllModule) {
        return g_dllModule;
    }
    return GetENTModuleHandle();
}

const std::string& GetModDir() {
    return g_modDir;
}

const std::string& GetUserdataDir() {
    return g_userdataDir;
}

std::string GetGameDir() {
    static std::string cachedGameDir = [] {
        char path[MAX_PATH] = {};
        DWORD len = GetModuleFileNameA(nullptr, path, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) {
            return std::string();
        }
        for (size_t i = len; i > 0; --i) {
            if (path[i - 1] == '\\' || path[i - 1] == '/') {
                path[i] = '\0';
                return std::string(path);
            }
        }
        return std::string();
    }();
    return cachedGameDir;
}

void Log(GhLogLevel level, const char* message) {
    if (g_host && g_host->log && message) {
        g_host->log(static_cast<int32_t>(level), "ENT", message);
    }
}

bool IsShuttingDown() {
    return InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0;
}

} // namespace gh_ent

/* ============================================================================
 * GameHub Standard Native Mod Entrypoints (ONLY exports of ENT.ghmod.dll)
 * ============================================================================ */

extern "C" GH_EXPORT int32_t GH_CALL gh_mod_init(const GhHostApi* host, const GhModInfo* mod_info) {
    if (!host || host->api_version < GH_MOD_API_VERSION || !host->query_service) {
        return -1;
    }
    if (g_initialized) {
        return 0;
    }

    InterlockedExchange(&g_shuttingDown, 0);
    g_host = host;

    if (mod_info) {
        if (mod_info->mod_dir && *mod_info->mod_dir) {
            g_modDir = mod_info->mod_dir;
        }
        if (mod_info->userdata_dir && *mod_info->userdata_dir) {
            g_userdataDir = mod_info->userdata_dir;
        }
        if (mod_info->module_handle) {
            g_registeredModule = static_cast<HMODULE>(mod_info->module_handle);
        }
    }
    if (!g_registeredModule) {
        g_registeredModule = gh_ent::GetDllModuleHandle();
    }

    g_scriptFiber = static_cast<const GhScriptFiberService*>(
        host->query_service(GH_SERVICE_SCRIPT_FIBER, GH_SERVICE_SCRIPT_FIBER_VERSION)
    );
    if (!g_scriptFiber || !g_scriptFiber->register_script || !g_scriptFiber->native_begin ||
        !g_scriptFiber->native_push_u64 || !g_scriptFiber->native_call || !g_scriptFiber->wait_ms) {
        gh_ent::Log(GH_LOG_ERROR, "Required service 'gamehub.script_fiber' v1 is unavailable");
        g_scriptFiber = nullptr;
        g_host = nullptr;
        return -2;
    }

    g_input = static_cast<const GhInputService*>(
        host->query_service(GH_SERVICE_INPUT, GH_SERVICE_INPUT_VERSION)
    );
    if (!g_input) {
        gh_ent::Log(GH_LOG_WARN, "Optional service 'gamehub.input' v1 unavailable; keyboard callbacks disabled");
    }

    g_render = static_cast<const GhRenderService*>(
        host->query_service(GH_SERVICE_RENDER, GH_SERVICE_RENDER_VERSION)
    );
    if (!g_render) {
        gh_ent::Log(GH_LOG_WARN, "Optional service 'gamehub.render' v1 unavailable; texture previews disabled");
    }

    g_initialized = true;

    scriptRegister(g_registeredModule, ScriptMain);
    keyboardHandlerRegister(OnKeyboardMessage);

    char buf[256];
    std::snprintf(
        buf,
        sizeof(buf),
        "Enhanced Native Trainer initialized via GameHub Native ABI v%u (build=%d, eGameVersion=%d)",
        host->api_version,
        g_scriptFiber->get_game_build ? g_scriptFiber->get_game_build() : -1,
        static_cast<int>(getGameVersion())
    );
    gh_ent::Log(GH_LOG_INFO, buf);
    return 0;
}

extern "C" GH_EXPORT void GH_CALL gh_mod_shutdown(void) {
    if (!g_initialized) {
        return;
    }

    gh_ent::Log(GH_LOG_INFO, "Enhanced Native Trainer shutting down");
    InterlockedExchange(&g_shuttingDown, 1);

    keyboardHandlerUnregister(OnKeyboardMessage);

    // Unregister any remaining keyboard/present dispatchers cleanly.
    AcquireSRWLockExclusive(&g_cbLock);
    g_keyHandlerCount = 0;
    bool unregKey = g_keyDispatcherRegistered;
    g_keyDispatcherRegistered = false;
    g_presentCallbackCount = 0;
    bool unregPresent = g_presentDispatcherRegistered;
    g_presentDispatcherRegistered = false;
    ReleaseSRWLockExclusive(&g_cbLock);

    if (unregKey && g_input && g_input->unregister_key_callback) {
        g_input->unregister_key_callback(&GhKeyDispatcher);
    }
    if (unregPresent && g_render && g_render->unregister_present_callback) {
        g_render->unregister_present_callback(&GhPresentDispatcher);
    }

    scriptUnregister(ScriptMain);
    if (g_registeredModule) {
        scriptUnregister(g_registeredModule);
    }

    // Run ENT cleanup (removes inline native hooks, saves settings, closes SQLite DB).
    // Because g_shuttingDown is set, WAIT()/native calls inside ScriptTidyUp() are safe no-ops.
    ScriptTidyUp();

    g_initialized = false;
    g_scriptFiber = nullptr;
    g_input = nullptr;
    g_render = nullptr;
    g_host = nullptr;
    g_registeredModule = nullptr;
}

/* ============================================================================
 * Internal Bridge Implementing inc/main.h Declarations via GhHostApi Services
 * ============================================================================ */

int createTexture(const char* texFileName) {
    if (!g_render || !g_render->create_texture || !texFileName || gh_ent::IsShuttingDown()) {
        return -1;
    }
    return g_render->create_texture(texFileName);
}

void drawTexture(
    int id, int index, int level, int time,
    float sizeX, float sizeY, float centerX, float centerY,
    float posX, float posY, float rotation, float screenHeightScaleFactor,
    float r, float g, float b, float a
) {
    if (!g_render || !g_render->draw_texture || id < 0 || gh_ent::IsShuttingDown()) {
        return;
    }
    g_render->draw_texture(
        id, index, level, time,
        sizeX, sizeY, centerX, centerY,
        posX, posY, rotation, screenHeightScaleFactor,
        r, g, b, a
    );
}

void presentCallbackRegister(PresentCallback cb) {
    if (!cb || !g_render || !g_render->register_present_callback) {
        return;
    }
    bool needRegister = false;
    AcquireSRWLockExclusive(&g_cbLock);
    bool exists = false;
    for (size_t i = 0; i < g_presentCallbackCount; ++i) {
        if (g_presentCallbacks[i] == cb) {
            exists = true;
            break;
        }
    }
    if (!exists && g_presentCallbackCount < kMaxCallbacks) {
        g_presentCallbacks[g_presentCallbackCount++] = cb;
        if (!g_presentDispatcherRegistered) {
            g_presentDispatcherRegistered = true;
            needRegister = true;
        }
    }
    ReleaseSRWLockExclusive(&g_cbLock);

    if (needRegister) {
        g_render->register_present_callback(&GhPresentDispatcher);
    }
}

void presentCallbackUnregister(PresentCallback cb) {
    if (!cb) {
        return;
    }
    bool needUnregister = false;
    AcquireSRWLockExclusive(&g_cbLock);
    for (size_t i = 0; i < g_presentCallbackCount; ++i) {
        if (g_presentCallbacks[i] == cb) {
            for (size_t j = i + 1; j < g_presentCallbackCount; ++j) {
                g_presentCallbacks[j - 1] = g_presentCallbacks[j];
            }
            g_presentCallbacks[--g_presentCallbackCount] = nullptr;
            break;
        }
    }
    if (g_presentCallbackCount == 0 && g_presentDispatcherRegistered) {
        g_presentDispatcherRegistered = false;
        needUnregister = true;
    }
    ReleaseSRWLockExclusive(&g_cbLock);

    if (needUnregister && g_render && g_render->unregister_present_callback) {
        g_render->unregister_present_callback(&GhPresentDispatcher);
    }
}

void keyboardHandlerRegister(KeyboardHandler handler) {
    if (!handler || !g_input || !g_input->register_key_callback) {
        return;
    }
    bool needRegister = false;
    AcquireSRWLockExclusive(&g_cbLock);
    bool exists = false;
    for (size_t i = 0; i < g_keyHandlerCount; ++i) {
        if (g_keyHandlers[i] == handler) {
            exists = true;
            break;
        }
    }
    if (!exists && g_keyHandlerCount < kMaxCallbacks) {
        g_keyHandlers[g_keyHandlerCount++] = handler;
        if (!g_keyDispatcherRegistered) {
            g_keyDispatcherRegistered = true;
            needRegister = true;
        }
    }
    ReleaseSRWLockExclusive(&g_cbLock);

    if (needRegister) {
        g_input->register_key_callback(&GhKeyDispatcher);
    }
}

void keyboardHandlerUnregister(KeyboardHandler handler) {
    if (!handler) {
        return;
    }
    bool needUnregister = false;
    AcquireSRWLockExclusive(&g_cbLock);
    for (size_t i = 0; i < g_keyHandlerCount; ++i) {
        if (g_keyHandlers[i] == handler) {
            for (size_t j = i + 1; j < g_keyHandlerCount; ++j) {
                g_keyHandlers[j - 1] = g_keyHandlers[j];
            }
            g_keyHandlers[--g_keyHandlerCount] = nullptr;
            break;
        }
    }
    if (g_keyHandlerCount == 0 && g_keyDispatcherRegistered) {
        g_keyDispatcherRegistered = false;
        needUnregister = true;
    }
    ReleaseSRWLockExclusive(&g_cbLock);

    if (needUnregister && g_input && g_input->unregister_key_callback) {
        g_input->unregister_key_callback(&GhKeyDispatcher);
    }
}

void scriptWait(DWORD time) {
    if (!g_scriptFiber || !g_scriptFiber->wait_ms || gh_ent::IsShuttingDown()) {
        return;
    }
    g_scriptFiber->wait_ms(static_cast<uint32_t>(time));
}

void scriptRegister(HMODULE module, void (*LP_SCRIPT_MAIN)()) {
    if (!g_scriptFiber || !g_scriptFiber->register_script || !LP_SCRIPT_MAIN) {
        return;
    }
    g_scriptFiber->register_script(static_cast<void*>(module), LP_SCRIPT_MAIN);
}

void scriptRegisterAdditionalThread(HMODULE module, void (*LP_SCRIPT_MAIN)()) {
    if (!g_scriptFiber || !LP_SCRIPT_MAIN) {
        return;
    }
    if (g_scriptFiber->register_additional_script) {
        g_scriptFiber->register_additional_script(static_cast<void*>(module), LP_SCRIPT_MAIN);
    } else if (g_scriptFiber->register_script) {
        g_scriptFiber->register_script(static_cast<void*>(module), LP_SCRIPT_MAIN);
    }
}

void scriptUnregister(HMODULE module) {
    if (!g_scriptFiber || !g_scriptFiber->unregister_script) {
        return;
    }
    g_scriptFiber->unregister_script(static_cast<void*>(module));
}

void scriptUnregister(void (*LP_SCRIPT_MAIN)()) {
    if (!g_scriptFiber || !LP_SCRIPT_MAIN) {
        return;
    }
    if (g_scriptFiber->unregister_script_fn) {
        g_scriptFiber->unregister_script_fn(LP_SCRIPT_MAIN);
    } else if (g_scriptFiber->unregister_script && g_registeredModule) {
        g_scriptFiber->unregister_script(static_cast<void*>(g_registeredModule));
    }
}

void nativeInit(UINT64 hash) {
    if (!g_scriptFiber || !g_scriptFiber->native_begin || gh_ent::IsShuttingDown()) {
        return;
    }
    g_scriptFiber->native_begin(static_cast<uint64_t>(hash));
}

void nativePush64(UINT64 val) {
    if (!g_scriptFiber || !g_scriptFiber->native_push_u64 || gh_ent::IsShuttingDown()) {
        return;
    }
    g_scriptFiber->native_push_u64(static_cast<uint64_t>(val));
}

PUINT64 nativeCall() {
    if (!g_scriptFiber || !g_scriptFiber->native_call || gh_ent::IsShuttingDown()) {
        g_zeroNativeReturn[0] = 0;
        g_zeroNativeReturn[1] = 0;
        g_zeroNativeReturn[2] = 0;
        g_zeroNativeReturn[3] = 0;
        return g_zeroNativeReturn;
    }
    uint64_t* res = g_scriptFiber->native_call();
    if (!res) {
        g_zeroNativeReturn[0] = 0;
        g_zeroNativeReturn[1] = 0;
        g_zeroNativeReturn[2] = 0;
        g_zeroNativeReturn[3] = 0;
        return g_zeroNativeReturn;
    }
    return reinterpret_cast<PUINT64>(res);
}

UINT64* getGlobalPtr(int globalId) {
    if (!g_scriptFiber || !g_scriptFiber->get_global_ptr || gh_ent::IsShuttingDown()) {
        return nullptr;
    }
    return reinterpret_cast<UINT64*>(g_scriptFiber->get_global_ptr(static_cast<int32_t>(globalId)));
}

int worldGetAllVehicles(int* arr, int arrSize) {
    if (!g_scriptFiber || !g_scriptFiber->world_get_vehicles || !arr || arrSize <= 0 || gh_ent::IsShuttingDown()) {
        return 0;
    }
    return static_cast<int>(g_scriptFiber->world_get_vehicles(arr, arrSize));
}

int worldGetAllPeds(int* arr, int arrSize) {
    if (!g_scriptFiber || !g_scriptFiber->world_get_peds || !arr || arrSize <= 0 || gh_ent::IsShuttingDown()) {
        return 0;
    }
    return static_cast<int>(g_scriptFiber->world_get_peds(arr, arrSize));
}

int worldGetAllObjects(int* arr, int arrSize) {
    if (!g_scriptFiber || !g_scriptFiber->world_get_objects || !arr || arrSize <= 0 || gh_ent::IsShuttingDown()) {
        return 0;
    }
    return static_cast<int>(g_scriptFiber->world_get_objects(arr, arrSize));
}

int worldGetAllPickups(int* arr, int arrSize) {
    if (!g_scriptFiber || !g_scriptFiber->world_get_pickups || !arr || arrSize <= 0 || gh_ent::IsShuttingDown()) {
        return 0;
    }
    return static_cast<int>(g_scriptFiber->world_get_pickups(arr, arrSize));
}

BYTE* getScriptHandleBaseAddress(int handle) {
    if (!g_scriptFiber || !g_scriptFiber->get_entity_base_address || gh_ent::IsShuttingDown()) {
        return nullptr;
    }
    return reinterpret_cast<BYTE*>(g_scriptFiber->get_entity_base_address(handle));
}

eGameVersion getGameVersion() {
    if (g_scriptFiber && g_scriptFiber->get_game_build) {
        int32_t build = g_scriptFiber->get_game_build();
        if (build >= 0) {
            return MapBuildNumberToGameVersion(build);
        }
    }
    if (g_host && g_host->get_game_version) {
        int32_t build = ParseBuildFromVersionString(g_host->get_game_version());
        if (build >= 0) {
            return MapBuildNumberToGameVersion(build);
        }
    }
    return VER_UNK;
}
