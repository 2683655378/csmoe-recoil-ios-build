#ifndef WPN_RECOIL_GATEWAY_H
#define WPN_RECOIL_GATEWAY_H
#include "wpn_recoil_host.h"
class CBasePlayer;
struct edict_s;
struct entvars_s;
struct usercmd_s;
struct local_state_s;
struct ref_params_s;
namespace recoil_engine {
void RegisterConfig();
void Forget(CBasePlayer *);
void Attach(CBasePlayer *, const char *classname, int weapon);
bool TryFire(CBasePlayer *, bool onGround, bool held, bool reloading);
void Reloaded(CBasePlayer *);
void Frame(CBasePlayer *, const entvars_s *);
void Publish(CBasePlayer *, const entvars_s *);
void ClientRegister();
void ClientReset();
void ClientFrame(CBasePlayer *, const local_state_s *, local_state_s *, const usercmd_s *, double);
void ClientAnimate(double);
void ClientCamera(ref_params_s *);
}
#endif
