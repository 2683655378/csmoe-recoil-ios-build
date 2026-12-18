#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "../moe_cfg.h"
#include <stdlib.h>

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ============================================================================
// 通用检视（mp_csgoinspect 1 + 控制台 inspect）
//
// 任意武器在自己 scripts/<类名>.txt 里写下面几行就能用，最多 8 个动作：
//
//   InspectAnim = {8}             // 单个动作：固定播它
//   InspectAnim = {8, 9, 10}      // 多个动作：默认每次随机挑一个
//
//   InspectTime = {3.0}           // 所有动作共用 3 秒
//   InspectTime = {3.0, 3.0, 2.5} // 与 InspectAnim 按下标一一配对
//                                 // 个数少于动作数时，多出来的动作回落第一个时长
//
//   InspectRandom: 1    // 默认 1：多个动作随机；填 0：永远只播第一个
//   InspectEnabled: 1   // 默认 1；填 0 = 这把武器完全不响应检视
//
// 只写一个序列号 → 单一检视动作；写多个序列号 → 默认随机，InspectRandom 填 0 固定第一个。
// 键值分隔符 : 和 = 都认；花括号、逗号、空格都会被跳过。
//
// knife / 投掷物走这里；AK47 保留自己的 Inspect 实现（官方原样），会覆盖这里。
// ============================================================================
#define INSPECT_MAX_ANIMS	8

void CBasePlayerWeapon::Inspect()
{
#ifndef CLIENT_DLL
	if (!m_pPlayer)
		return;

	// 投掷流程中不打断（普通武器这两个值恒为 invalid，不会命中）
	if (m_flStartThrow != invalid_time_point || m_flReleaseThrow != invalid_time_point)
		return;

	// 配置名 = 武器类名（weapon_knife / weapon_flashbang / weapon_ak47 ...）
	const char *pszCfg = STRING(pev->classname);

	if (!MCFG_Int(pszCfg, "InspectEnabled", 1))
		return;		// 1 = 开，0 = 关

	if (InspectNeedsAmmo() && m_iPrimaryAmmoType >= 0 && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		return;		// 没弹药不检视（近战 m_iPrimaryAmmoType = -1，不影响）

	// 动作列表：没配 InspectAnim（或写成 -1）= 这把武器不做检视
	float flAnims[INSPECT_MAX_ANIMS];
	float flTimes[INSPECT_MAX_ANIMS];

	const int iAnimCount = MCFG_List(pszCfg, "InspectAnim", "-1", flAnims, INSPECT_MAX_ANIMS);

	if (iAnimCount <= 0 || flAnims[0] < 0.0f)
		return;

	int iCount = 0;

	for (int i = 0; i < iAnimCount; i++)
	{
		if (flAnims[i] < 0.0f)
			break;		// 列表里出现负数就截断

		iCount++;
	}

	if (iCount <= 0)
		return;

	// 时长列表：可只写一个（共用），也可与动作数一一配对
	const int iTimeCount = MCFG_List(pszCfg, "InspectTime", "3.0", flTimes, INSPECT_MAX_ANIMS);

	// 还没到能检视的时刻（部署门槛 / 上一次检视没播完）
	if (gpGlobals->time <= m_flNextCfgInspect)
		return;

	// 选哪一帧：多动作且开了随机就随机挑，否则永远第一个
	int iPick = 0;

	if (iCount > 1 && MCFG_Int(pszCfg, "InspectRandom", 1))
		iPick = RANDOM_LONG(0, iCount - 1);

	const int iAnim = (int)flAnims[iPick];

	float flTime = 3.0f;

	if (iTimeCount > 1)
		flTime = flTimes[(iPick < iTimeCount) ? iPick : 0];
	else if (iTimeCount == 1)
		flTime = flTimes[0];

	if (flTime <= 0.0f)
		flTime = 3.0f;

	m_flCfgInspectTime = flTime;

	SendWeaponAnim(iAnim, 0);
	m_flNextCfgInspect = gpGlobals->time + duration_t(flTime);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flTime);
#endif
}

duration_t CBasePlayerWeapon::GetInspectTime()
{
	return duration_t(m_flCfgInspectTime);
}

}
