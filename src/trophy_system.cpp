#include "trophy_system.hpp"

#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <unordered_set>

#include <orbis/NpTrophy.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>

namespace saeko {

namespace {

bool g_initialized = false;
bool g_init_attempted = false;
int32_t g_context = -1;
int32_t g_handle = -1;
std::unordered_set<int32_t> g_unlocked_ids;

int32_t resolve_trophy_id(const std::string& name) {
    static const std::unordered_map<std::string, int32_t> kMap = {
        {"CHAPTER_1",           1},
        {"CHAPTER_2",           2},
        {"CHAPTER_3",           3},
        {"ENDING_G",            4},
        {"ENDING_ATONEMENT",    5},
        {"ENDING_SUICIDE",      6},
        {"BADEND_PACIFIST",     7},
        {"DIE_TWICE",           8},
        {"BADEND_INSANE",       9},
        {"CHANGE_OF_HEART",    10},
        {"AKARI_EATS_CAKE",    11},
        {"READ_ALL_NOVELPAGES",12},
        {"OWN_ALL_OBJECTS",    13},
        {"READ_ALL_MAILS",     14},
        {"SUKEBO_MASTER",      15},
        {"ENDLESS",            16},
        {"SUKEBO_SQUISHED",    17},
        {"ATTEMPT_KINA",       18},
        {"ATTEMPT_YUI",        19},
        {"ATTEMPT_SHIMON",     20}
    };
    auto it = kMap.find(name);
    return (it != kMap.end()) ? it->second : -1;
}

}  // namespace

bool TrophySystem::init() {
    if (g_initialized) return true;
    if (g_init_attempted) return false;
    g_init_attempted = true;

    sceSysmoduleLoadModule(ORBIS_SYSMODULE_NP_TROPHY);

    OrbisUserServiceUserId user_id = 0;
    if (sceUserServiceGetInitialUser(&user_id) < 0) {
        std::printf("[SAEKO][Trophy] No se pudo obtener user_id inicial.\n");
        return false;
    }

    int32_t ret = sceNpTrophyCreateContext(&g_context, user_id, 0, 0);
    if (ret < 0) {
        std::printf("[SAEKO][Trophy] CreateContext fallo: 0x%08X\n", ret);
        return false;
    }

    ret = sceNpTrophyCreateHandle(&g_handle);
    if (ret < 0) {
        std::printf("[SAEKO][Trophy] CreateHandle fallo: 0x%08X\n", ret);
        shutdown();
        return false;
    }

    ret = sceNpTrophyRegisterContext(g_context, g_handle, 0);
    if (ret < 0) {
        std::printf("[SAEKO][Trophy] RegisterContext fallo: 0x%08X\n", ret);
        shutdown();
        return false;
    }

    g_initialized = true;
    std::printf("[SAEKO][Trophy] Sistema de trofeos PS4 inicializado.\n");
    return true;
}

void TrophySystem::shutdown() {
    if (g_handle >= 0) {
        sceNpTrophyDestroyHandle(g_handle);
        g_handle = -1;
    }
    if (g_context >= 0) {
        sceNpTrophyDestroyContext(g_context);
        g_context = -1;
    }

    g_initialized = false;
}

bool TrophySystem::unlock(const std::string& internal_name) {
    const int32_t tid = resolve_trophy_id(internal_name);
    if (tid <= 0) return false;
    if (g_unlocked_ids.count(tid)) return true;

    if (!g_initialized && !init()) {
        return false;
    }

    int32_t plat_id = -1;
    const int32_t ret = sceNpTrophyUnlockTrophy(g_context, g_handle, tid, &plat_id);
    if (ret == 0 || ret == static_cast<int32_t>(0x8055160F)) {
        g_unlocked_ids.insert(tid);
        std::printf("[SAEKO][Trophy] Desbloqueado [%03d] %s (plat=%d)\n",
                    tid, internal_name.c_str(), plat_id);
        return true;
    }
    std::printf("[SAEKO][Trophy] Error al desbloquear %s: 0x%08X\n",
                internal_name.c_str(), ret);
    return false;
}

}  // namespace saeko
