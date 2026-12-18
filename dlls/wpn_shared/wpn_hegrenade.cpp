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
#include "wpn_hegrenade.h"
#include "moe_cfg.h"
#include "wpn_run.h"

// ============================================================================
// CHEGrenade 配置表：scripts/weapon_hegrenade.txt（键名与主武器一致）
// 动作序列/拉环/投掷/待机全部走公用投掷物动作（wpn_grenade_action.h）
// ============================================================================
static const char *s_pszCfg = "weapon_hegrenade";

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

#include "wpn_grenade_action.h"

// 强制适配：没有 scripts/weapon_hegrenade.txt 时这把投掷物整个不可用
static bool HEG_HasCfg()
{
	static int iState = -1;		// -1 未知 / 0 没有 / 1 有

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}


static GrenadeActCfg HEG_Cfg(unsigned short *pusEvent)
{
	GrenadeActCfg c;
	c.pszCfg = s_pszCfg;
	c.iId = WEAPON_HEGRENADE;
	c.iThrowKind = GRENADE_THROW_HE;
	c.bHasEvent = true;
	c.pusEvent = pusEvent;
	c.pszShoutGR = "Fireinthehole_Grenade_GR.wav";
	c.pszShoutBL = "Fireinthehole_grenade_BL.wav";
	return c;
}

LINK_ENTITY_TO_CLASS(weapon_hegrenade, CHEGrenade)

void CHEGrenade::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_hegrenade");

	GrenadeAct_Spawn(this, HEG_Cfg(&m_usCreateExplosion));
	m_flNextRunIdle = gpGlobals->time;
}

void CHEGrenade::Precache(void)
{
	GrenadeAct_Precache(this, HEG_Cfg(&m_usCreateExplosion));
}

int CHEGrenade::GetItemInfo(ItemInfo *p)
{
	return GrenadeAct_GetItemInfo(this, HEG_Cfg(NULL), p);
}

BOOL CHEGrenade::Deploy(void)
{
	return GrenadeAct_Deploy(this, HEG_Cfg(&m_usCreateExplosion), HEG_HasCfg(), m_flNextRunIdle);
}

BOOL CHEGrenade::CanHolster(void)
{
	return CBasePlayerWeapon::CanHolster();
}

void CHEGrenade::Holster(int skiplocal)
{
	GrenadeAct_Holster(this, HEG_Cfg(NULL));
}

void CHEGrenade::PrimaryAttack(void)
{
	GrenadeAct_PrimaryAttack(this, HEG_Cfg(&m_usCreateExplosion), HEG_HasCfg());
}

void CHEGrenade::SecondaryAttack(void)
{
}

void CHEGrenade::WeaponIdle(void)
{
	GrenadeAct_WeaponIdle(this, HEG_Cfg(&m_usCreateExplosion), HEG_HasCfg(), m_flNextRunIdle);
}

// 投掷物检视：三把武器共用公用检视（wpn_inspect.cpp），动作/时长/开关全读自己的 txt
void CHEGrenade::Inspect()
{
	GrenadeAct_Inspect(this, m_flNextRunIdle);
}

BOOL CHEGrenade::CanDeploy(void)
{
	return GrenadeAct_CanDeploy(this, HEG_HasCfg());
}

}
