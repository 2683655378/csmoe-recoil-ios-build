#ifndef WPN_RECOIL_GATEWAY_H
#define WPN_RECOIL_GATEWAY_H
#include "wpn_recoil_host.h"
// CSMoE splits its shared classes into namespace cl (client / prediction) and
// namespace sv (server).  The hand-off draft forward-declared a global
// CBasePlayer which never matches the real classes; follow the engine's
// convention so the prototypes bind to the right type on both builds.
#ifdef CLIENT_DLL
namespace cl {
class CBasePlayer;
}
#else
namespace sv {
class CBasePlayer;
}
#endif

struct edict_s;
struct entvars_s;
struct usercmd_s;
struct local_state_s;
struct ref_params_s;

namespace recoil_engine {
#ifdef CLIENT_DLL
typedef cl::CBasePlayer PlayerClass;
#else
typedef sv::CBasePlayer PlayerClass;
#endif

void RegisterConfig();
void Forget(PlayerClass *);
void ResetPlayer(PlayerClass *);
void Attach(PlayerClass *, const char *classname, int weapon);
bool TryFire(PlayerClass *, bool onGround, bool held, bool reloading);
void Reloaded(PlayerClass *);
void Frame(PlayerClass *, const entvars_s *);
void Publish(PlayerClass *, const entvars_s *);
void ClientRegister();
void ClientReset();
void ClientFrame(PlayerClass *, const local_state_s *, local_state_s *, const usercmd_s *, double);
void ClientAnimate(double);
void ClientCamera(ref_params_s *);
}
#endif
