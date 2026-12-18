/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc.
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "wpn_grenvoice.h"
#include "wpn_flashbang.h"
#include "moe_cfg.h"
#include "wpn_run.h"

// ============================================================================
// CFlashbang 配置表：scripts/weapon_flashbang.txt（键名与主武器一致）
// 动作序列/拉环/投掷/待机全部走公用投掷物动作（wpn_grenade_action.h）
// ============================================================================
static const char *s_pszCfg = "weapon_flashbang";

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

#include "wpn_grenade_action.h"

// 强制适配：没有 scripts/weapon_flashbang.txt 时这把投掷物整个不可用
static bool FB_HasCfg()
{
	static int iState = -1;		// -1 未知 / 0 没有 / 1 有

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}


static GrenadeActCfg FB_Cfg(unsigned short *pusEvent)
{
	GrenadeActCfg c;
	c.pszCfg = s_pszCfg;
	c.iId = WEAPON_FLASHBANG;
	c.iThrowKind = GRENADE_THROW_FLASH;
	c.bHasEvent = false;
	c.pusEvent = pusEvent;
	c.pszShoutGR = "Fireinthehole_Flashbang_GR.wav";
	c.pszShoutBL = "Fireinthehole_Flashbang_BL.wav";
	return c;
}

LINK_ENTITY_TO_CLASS(weapon_flashbang, CFlashbang)

void CFlashbang::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_flashbang");

	GrenadeAct_Spawn(this, FB_Cfg(NULL));
	m_flNextRunIdle = gpGlobals->time;
}

void CFlashbang::Precache(void)
{
	GrenadeAct_Precache(this, FB_Cfg(NULL));
}

int CFlashbang::GetItemInfo(ItemInfo *p)
{
	return GrenadeAct_GetItemInfo(this, FB_Cfg(NULL), p);
}

BOOL CFlashbang::Deploy(void)
{
	return GrenadeAct_Deploy(this, FB_Cfg(NULL), FB_HasCfg(), m_flNextRunIdle);
}

void CFlashbang::Holster(int skiplocal)
{
	GrenadeAct_Holster(this, FB_Cfg(NULL));
}

void CFlashbang::PrimaryAttack(void)
{
	GrenadeAct_PrimaryAttack(this, FB_Cfg(NULL), FB_HasCfg());
}

void CFlashbang::SecondaryAttack(void)
{
}

void CFlashbang::WeaponIdle(void)
{
	GrenadeAct_WeaponIdle(this, FB_Cfg(NULL), FB_HasCfg(), m_flNextRunIdle);
}

// 投掷物检视：三把武器共用公用检视（wpn_inspect.cpp），动作/时长/开关全读自己的 txt
void CFlashbang::Inspect()
{
	GrenadeAct_Inspect(this, m_flNextRunIdle);
}

BOOL CFlashbang::CanDeploy(void)
{
	return GrenadeAct_CanDeploy(this, FB_HasCfg());
}

}
