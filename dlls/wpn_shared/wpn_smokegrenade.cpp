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
#include "wpn_smokegrenade.h"
#include "moe_cfg.h"
#include "wpn_run.h"

// ============================================================================
// CSmokeGrenade 配置表：scripts/weapon_smokegrenade.txt（键名与主武器一致）
// 动作序列/拉环/投掷/待机全部走公用投掷物动作（wpn_grenade_action.h）
// ============================================================================
static const char *s_pszCfg = "weapon_smokegrenade";

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

#include "wpn_grenade_action.h"

// 强制适配：没有 scripts/weapon_smokegrenade.txt 时这把投掷物整个不可用
static bool SG_HasCfg()
{
	static int iState = -1;		// -1 未知 / 0 没有 / 1 有

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}


static GrenadeActCfg SG_Cfg(unsigned short *pusEvent)
{
	GrenadeActCfg c;
	c.pszCfg = s_pszCfg;
	c.iId = WEAPON_SMOKEGRENADE;
	c.iThrowKind = GRENADE_THROW_SMOKE;
	c.bHasEvent = true;
	c.pusEvent = pusEvent;
	c.pszShoutGR = "Fireinthehole_Smoke_GR.wav";
	c.pszShoutBL = "Fireinthehole_smoke_BL.wav";
	return c;
}

LINK_ENTITY_TO_CLASS(weapon_smokegrenade, CSmokeGrenade)

void CSmokeGrenade::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_smokegrenade");

	GrenadeAct_Spawn(this, SG_Cfg(&m_usCreateSmoke));
	m_flNextRunIdle = gpGlobals->time;
}

void CSmokeGrenade::Precache(void)
{
	GrenadeAct_Precache(this, SG_Cfg(&m_usCreateSmoke));
}

int CSmokeGrenade::GetItemInfo(ItemInfo *p)
{
	return GrenadeAct_GetItemInfo(this, SG_Cfg(NULL), p);
}

BOOL CSmokeGrenade::Deploy(void)
{
	return GrenadeAct_Deploy(this, SG_Cfg(&m_usCreateSmoke), SG_HasCfg(), m_flNextRunIdle);
}

void CSmokeGrenade::Holster(int skiplocal)
{
	GrenadeAct_Holster(this, SG_Cfg(NULL));
}

void CSmokeGrenade::PrimaryAttack(void)
{
	GrenadeAct_PrimaryAttack(this, SG_Cfg(&m_usCreateSmoke), SG_HasCfg());
}

void CSmokeGrenade::SecondaryAttack(void)
{
}

void CSmokeGrenade::WeaponIdle(void)
{
	GrenadeAct_WeaponIdle(this, SG_Cfg(&m_usCreateSmoke), SG_HasCfg(), m_flNextRunIdle);
}

// 投掷物检视：三把武器共用公用检视（wpn_inspect.cpp），动作/时长/开关全读自己的 txt
void CSmokeGrenade::Inspect()
{
	GrenadeAct_Inspect(this, m_flNextRunIdle);
}

BOOL CSmokeGrenade::CanDeploy(void)
{
	return GrenadeAct_CanDeploy(this, SG_HasCfg());
}

}
