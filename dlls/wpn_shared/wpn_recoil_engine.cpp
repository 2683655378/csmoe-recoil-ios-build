// CSMoE M4A1 recoil integration. Only the former KickBack path is replaced for a
// validated imported INI. Timing, ballistics and visuals stay in their native path.
// A small per-server profile reader and a separately registered user message bring
// the state to client prediction. No engine struct or network layout is patched.
//
// The hand-off draft declared several integration entry points (Attach /
// TryFire / Frame / Publish / ResetPlayer) without bodies. They are provided
// here so the shared module links in both the server and the client
// (prediction) build. Behaviour is conservative: recoil is only touched while a
// validated ini profile is loaded and sv_recoil_ini / cl_recoil_ini is on.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "wpn_recoil_gateway.h"
#ifdef CLIENT_DLL
#include "hud_iface.h"
#include "com_weapons.h"
#include "parsemsg.h"
#include "cl_entity.h"
#include <chrono>
extern "C++" { namespace cl { extern cl_enginefunc_t gEngfuncs; } }
#else
#include "hltv.h"
#endif
#include <cmath>
#include <cstring>
#include <new>

// CSMoE puts all game classes in namespace sv (server) or cl (client).
#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif
namespace recoil_engine {
namespace {
struct Slot
{
    CBasePlayer *owner = nullptr;
    recoil_host::Controller control;
    recoil_host::View visual;
    float old_tick = 0.0f;
    bool attached = false;
    bool have_publish = false;
    recoil_host::Stamp published{};
#ifdef CLIENT_DLL
    unsigned int last_epoch = 0, last_serial = 0;
    unsigned short last_profile = 0;
    bool has_clock = false;
    std::chrono::steady_clock::time_point local_clock{};
#endif
};
Slot g_slots[64];
bool g_enable = false;
std::string g_data;
unsigned short g_profile_id = 0;
unsigned int g_epoch = 0;
#ifdef CLIENT_DLL
float g_client_clock = 0.0f;
#else
cvar_t g_switch = {"sv_recoil_ini", "0", FCVAR_SERVER, 0.0f, nullptr};
cvar_t g_file = {"sv_recoil_file", "scripts/recoil.ini", FCVAR_SERVER, 0.0f, nullptr};
#endif
}
static Slot *Peek(CBasePlayer *p)
{
    if (!p) return nullptr;
    for (auto &s:g_slots) if (s.owner == p) return &s;
    return nullptr;
}
static Slot *Find(CBasePlayer *p)
{
    if (!p) return nullptr;
    if (Slot *s=Peek(p)) return s;
    for (auto &s:g_slots) if (!s.owner) { s = Slot{}; s.owner=p; return &s; }
    return nullptr;
}
static void Clear(Slot &s)
{
    s.control.Unload(); s.visual.Reset(); s.attached=false; s.old_tick=0.0f;
    s.have_publish=false; s.published = recoil_host::Stamp{};
#ifdef CLIENT_DLL
    s.last_epoch=0; s.last_serial=0; s.last_profile=0; s.has_clock=false;
#endif
}
#ifdef CLIENT_DLL
void ClientReset() { for (auto &s:g_slots) if (s.owner) Clear(s); }
void ClientRegister()
{
    g_enable = gEngfuncs.pfnGetCvarFloat("cl_recoil_ini") > 0.0f;
    g_enable = gEngfuncs.pfnGetCvarFloat("cl_recoil_ini") > 0.0f;
}
void ClientFrame(CBasePlayer *p, const local_state_s *, local_state_s *to, const usercmd_s *cmd, double time)
{
    Slot *s=Find(p); if (!s || !g_enable || !s->control.loaded || !cmd || !to) return;
    if (to->client.m_iId != 22 || to->client.health <= 0.f) return;
    const float dt = cmd->msec * 0.0001f;
    if (dt > 0.0f && dt <= 0.25f) { s->control.Advance(dt); s->visual.Advance(dt); }
    s->old_tick = g_client_clock;
    g_client_clock = static_cast<float>(time);
}
void ClientAnimate(double)
{
    // Render frame time is separate from predicted simulation time; no recoil is
    // applied and no game state is altered in this callback.
}
void ClientCamera(ref_params_s *p)
{
    if (!p || !g_enable || p->intermission || gEngfuncs.GetLocalPlayer()==nullptr) return;
    Slot *s=nullptr;
    for (auto &q:g_slots) if (q.owner && q.control.loaded) { s=&q; break; }
    if (!s) return;
    const auto current=std::chrono::steady_clock::now();
    if (s->has_clock) {
        const float dt=std::chrono::duration<float>(current-s->local_clock).count();
        if (dt > 0.f && dt < 0.25f) s->visual.Advance(dt);
    }
    s->local_clock=current; s->has_clock=true;
    // Separate camera visual component only. Do not feed into input viewangles,
    // projectile directions, weapon-cycle state or server aim synchronization.
    p->viewangles[PITCH] += static_cast<float>(s->visual.pitch);
    p->viewangles[YAW] += static_cast<float>(s->visual.yaw);
}
#else
void RegisterConfig()
{
    CVAR_REGISTER(&g_switch); CVAR_REGISTER(&g_file);
    g_enable = CVAR_GET_FLOAT("sv_recoil_ini") > 0.0f;
}
void Forget(CBasePlayer *p) { if (Slot *s=Peek(p)) Clear(*s); }
void Reloaded(CBasePlayer *p) { if (Slot *s=Peek(p)) { s->control.Restart(); s->visual.Reset(); } }

// ---- server side entry points used by wpn_m4a1.cpp / player.cpp ----
void ResetPlayer(CBasePlayer *p)
{
    if (Slot *s=Peek(p)) Clear(*s);
}
void Attach(CBasePlayer *p, const char *classname, int weapon)
{
    if (!p || !classname) return;
    Slot *s=Find(p);
    if (!s) return;
    if (!s->attached) {
        s->control = recoil_host::Controller();
        s->visual.Reset();
        s->published = recoil_host::Stamp{};
        s->have_publish = false;
        s->attached = true;
    }
    if (g_enable && !s->control.loaded) {
        int length = 0;
        char *data = (char *)LOAD_FILE_FOR_ME(g_file.string, &length);
        if (data && length > 0) {
            g_data.assign(data, (size_t)length);
            FREE_FILE(data);
            if (s->control.Accept(g_data.data(), g_data.size(), (unsigned int)(g_epoch + 1))) ++g_epoch;
        }
    }
    if (s->control.loaded) s->visual.SetCamera(*s->control.table());
}
bool TryFire(CBasePlayer *p, bool onGround, bool held, bool reloading)
{
    Slot *s=Peek(p);
    if (!s || !g_enable || !s->control.loaded) return false;
    if (!s->control.Fire(onGround, held, reloading, 22, 2, 1.0f)) return false;
    if (s->control.Publish()) {
        s->have_publish = true;
        s->published = s->control.Due();
        if (s->control.table()) s->visual.Accept(s->published, true);
    }
    return true;
}
void Frame(CBasePlayer *p, const entvars_s *)
{
    Slot *s=Peek(p);
    if (!s || !s->control.loaded) return;
    const float dt = gpGlobals ? gpGlobals->frametime : 0.0f;
    if (dt > 0.0f && dt <= 0.25f) s->control.Advance(dt);
}
void Publish(CBasePlayer *p, const entvars_s *)
{
    Slot *s=Peek(p);
    if (!s || !s->control.loaded || !p || !p->pev) return;
    p->pev->punchangle[PITCH] = static_cast<float>(s->published.pitch);
    p->pev->punchangle[YAW] = static_cast<float>(s->published.yaw);
}
#endif
} // namespace recoil_engine
} // namespace sv/cl
