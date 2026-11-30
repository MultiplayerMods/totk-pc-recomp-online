// ModRelay mods built into the game (docs/modrelay.md). tools/modrelay_online.py applies a mod's patch to a copy of the
// ExeFS before the lift, so the mod's module (subsdk9) is lifted and loaded like the game's, and writes
// modrelay_recomp.h (the ModRelay toolkit's integration report) next to layout.h in the generated folder. The mod's
// constructors are not in any init_array the game runs: they run here once, after the game's DT_INIT, as rtld would
// run DT_INIT. A mod exchanges its data with other players through memory buses that the ModRelay Hub finds in this
// process. The Hub is a Windows DLL started here when it is next to the executable: RemoteHub.dll, driven from the
// game's own menu (no window), else Hub.dll, with a window of its own.
// Without modrelay_recomp.h (an ordinary build) nothing here runs.
#include <string.h>

#include "modrelay.h"
#include "platform/platform.h"

#if __has_include("modrelay_recomp.h")
#include "modrelay_recomp.h"
#define MODRELAY_INITS MODRELAY_RECOMP_INIT_COUNT
#else
#define MODRELAY_INITS 0u
#endif

#define CTOR_DONE 2   // boot.c: a module's constructor state once its DT_INIT ran

static volatile int32_t constructed;

static int is_mod_module(const RtLoaded *m) {
#if MODRELAY_INITS
    for (unsigned i = 0; i < MODRELAY_INITS; i++)
        if (!strcmp(modrelay_recomp_inits[i].module, m->name)) return 1;
#else
    (void)m;
#endif
    return 0;
}

int rt_modrelay_ctor_state(const RtLoaded *m, uint32_t *state) {
    if (!is_mod_module(m)) return 0;
    *state = plat_cas32(&constructed, 0, 0) ? CTOR_DONE : 0;
    return 1;
}

#if MODRELAY_INITS && defined(_WIN32)
// Both Hubs export OpenHubWindow, which starts them on a thread of their own and returns (ModRelay host/window.cpp,
// host/remote.cpp): whichever file is there, renamed or not, starts.
static void open_hub(void) {
    static const char *const names[] = {"RemoteHub.dll", "Hub.dll"};
    char path[1024];
    if (!plat_exe_path(path, sizeof path)) return;
    char *dir = strrchr(path, '\\');
    if (!dir) return;
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
        if ((size_t)(dir + 1 - path) + strlen(names[i]) + 1 > sizeof path) return;
        strcpy(dir + 1, names[i]);
        void *hub = plat_lib_open(path);
        if (!hub) continue;
        unsigned long (*open)(void *) = (unsigned long (*)(void *))plat_lib_sym(hub, "OpenHubWindow");
        unsigned long error = open ? open(NULL) : 1;
        rt_log("modrelay: %s %s", names[i], error ? "found without a Hub to start" : "started");
        return;
    }
    rt_log("modrelay: no Hub (RemoteHub.dll or Hub.dll) next to the executable: open the Launcher on this process");
}
#else
static void open_hub(void) {}
#endif

void rt_modrelay_init(Cpu *c) {
#if MODRELAY_INITS
    if (!plat_cas32(&constructed, 0, 0)) {
        for (unsigned i = 0; i < MODRELAY_INITS; i++) {
            rt_log("modrelay: ENTER %s constructor %#llx", modrelay_recomp_inits[i].module,
                   (unsigned long long)modrelay_recomp_inits[i].address);
            rt_call(c, modrelay_recomp_inits[i].address, 0);
        }
        plat_xchg32(&constructed, 1);
        open_hub();
    }
#else
    (void)c;
#endif
}
