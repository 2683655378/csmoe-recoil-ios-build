// CSMoE M4A1 recoil integration. Only the former KickBack path is replaced for a
// validated imported INI. Timing, ballistics and visuals stay in their native path.
// A small per-server profile reader and a separately registered user message bring
// the state to client prediction. No engine struct or network layout is patched.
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

namespace recoil_engine {
namespace {
struct Slot
{
    CBasePlayer *owner = nullptr;
    recoil_host::Controller control;
    recoil_host::View visual;
    float old_tick = 0.0f;
    bool attached = false;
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
#ifdef CLIENT_DLL
    s.last_epoch=0; s.last_serial=0; s.last_profile=0; s.has_clock=false;
#endif
}
static CBasePlayerWeapon *Weapon(CBasePlayer *p)
{
    return p && p->m_pActiveItem && p->m_pActiveItem->IsWeapon() ? static_cast<CBasePlayerWeapon *>(p->m_pActiveItem->GetWeaponPtr()) : nullptr;
}
#ifdef CLIENT_DLL
void ClientReset() { if (Slot *s=Peek(&cl::player)) Clear(*s); }
void ClientRegister()
{
    g_enable = gEngfuncs.pfnGetCvarFloat("cl_recoil_ini") > 0.0f;
    Find(&cl::player);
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
    Slot *s=Peek(&cl::player);
    if (!p || !s || !g_enable || !s->control.loaded || p->intermission || gEngfuncs.GetLocalPlayer()==nullptr) return;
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
#endif
}
