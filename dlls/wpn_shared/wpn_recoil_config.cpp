// Engine VFS adapter. RECOIL.ini is an imported format, NOT a claim to enumerate
// every original behavior. Host load/refresh functions come from the integration.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "moe_cfg.h"
#include "string.h"
#include "wpn_recoil_config.h"

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif
namespace recoil_ini {
bool ReadFile(const char *path, std::string &text)
{
    text.clear();
    if (!path || !*path) return false;
#ifdef CLIENT_DLL
    int length = 0;
    char *data = (char *)gEngfuncs.COM_LoadFile((char *)path, 5, &length);
    if (!data || length < 0) return false;
    text.assign(data, (size_t)length);
    gEngfuncs.COM_FreeFile(data);
#else
    int length = 0;
    char *data = (char *)LOAD_FILE_FOR_ME((char *)path, &length);
    if (!data || length < 0) return false;
    text.assign(data, (size_t)length);
    FREE_FILE(data);
#endif
    return true;
}
} // namespace recoil_ini
} // namespace sv/cl