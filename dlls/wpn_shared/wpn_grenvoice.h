#pragma once

#ifndef CLIENT_DLL

#include "extdll.h"
#include "util.h"
#include "player.h"

// 这个头文件里的东西全在服务端命名空间（sv）里：
// CBasePlayer / GET_FILE_SIZE / EMIT_SOUND 都是 sv 里的符号，
// 而 wpn_*.cpp 在 include 之后才 open namespace，所以这里自己包一层。
namespace sv
{

// 女角色判定：直接看玩家实际模型（models/player/GR_ULP/BL_ULP 这套），
// 服务端读不到客户端的 cl_character，模型是最可靠的依据。
inline bool GrenadeVoiceIsFemale(CBasePlayer *pPlayer)
{
	if (!pPlayer)
		return false;

	const char *mdl = STRING(pPlayer->pev->model);

	if (!mdl || !mdl[0])
		return false;

	char low[128];
	int i = 0;

	for (; mdl[i] && i < (int)sizeof(low) - 1; ++i)
		low[i] = (mdl[i] >= 'A' && mdl[i] <= 'Z') ? (char)(mdl[i] + 32) : mdl[i];

	low[i] = 0;

	return strstr(low, "ulp") != NULL;
}

// 角色投掷物喊话：播 CF 语音包 sound/cf/<male|female>/MSG/<file>。
// 注意：GET_FILE_SIZE 要吃真实磁盘路径（带 sound/ 前缀），
// EMIT_SOUND 要吃声音名（相对 sound/），两者不能混用，否则永远判定“没文件”退回 1.6 radio。
inline void GrenadeShoutFireInTheHole(CBasePlayer *pPlayer, const char *pszGR, const char *pszBL)
{
	if (!pPlayer || !pszGR || !pszBL)
		return;

	const char *pszFile = (pPlayer->m_iTeam == TEAM_CT) ? pszGR : pszBL;
	const char *pszGender = GrenadeVoiceIsFemale(pPlayer) ? "female" : "male";

	char szDisk[160];
	char szSound[160];

	snprintf(szDisk, sizeof(szDisk), "sound/cf/%s/MSG/%s", pszGender, pszFile);

	if (GET_FILE_SIZE(szDisk) > 0)
	{
		snprintf(szSound, sizeof(szSound), "cf/%s/MSG/%s", pszGender, pszFile);
		EMIT_SOUND(ENT(pPlayer->pev), CHAN_AUTO, szSound, 1.0, ATTN_NORM);
		return;
	}

	// 该性别缺这条语音（女角色语音包早期没带手雷喊话）就退男声，
	// 男声也没有才退回 1.6 的 radio 兜底，保证不会完全没声。
	snprintf(szDisk, sizeof(szDisk), "sound/cf/male/MSG/%s", pszFile);

	if (GET_FILE_SIZE(szDisk) > 0)
	{
		snprintf(szSound, sizeof(szSound), "cf/male/MSG/%s", pszFile);
		EMIT_SOUND(ENT(pPlayer->pev), CHAN_AUTO, szSound, 1.0, ATTN_NORM);
		return;
	}

	pPlayer->Radio("%!MRAD_FIREINHOLE", "#Fire_in_the_hole");
}

}	// namespace sv

#endif
