/***
*	Made by MoeMod & TmNine!~
*	Modification by JustANoobQAQ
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
#include "wpn_desperado.h"
#include "moe_cfg.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ---- 配置助手：scripts/weapon_desperado.txt ----
#define DESP_INT(k, d)		MCFG_Int("weapon_desperado", k, d)
#define DESP_FLT(k, d)		MCFG_Float("weapon_desperado", k, d)
#define DESP_T(k, d)		duration_t(DESP_FLT(k, d))
#define DESP_MODEL(k, d)	(char *)MCFG_Str("weapon_desperado", k, d)
#define DESP_SND(k, d)		(char *)MCFG_Str("weapon_desperado", k, d)
#define DESP_ANIM(k, d)		DESP_INT(k, d)

enum desperado_e
{
	ANIM_IDLE_M = 0,
	ANIM_RUN_START_M,
	ANIM_RUN_IDLE_M,
	ANIM_RUN_END_M,
	ANIM_DRAW_M,
	ANIM_SHOOT_M,
	ANIM_RELOAD_M,
	ANIM_SWAB_M,	// Gold
	ANIM_IDLE_W,
	ANIM_RUN_START_W,
	ANIM_RUN_IDLE_W,
	ANIM_RUN_END_W,
	ANIM_DRAW_W,
	ANIM_SHOOT_W,
	ANIM_RELOAD_W,
	ANIM_SWAB_W	// Blue
};

// 锚点：让静态库链接时不会丢弃本文件（实体工厂注册在静态初始化里，无引用就会被丢）
int g_DesperadoLinkAnchor = 1;

LINK_ENTITY_TO_CLASS(weapon_desperado, CDesperado)

void CDesperado::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_desperado");

	Precache();
	m_iId = WEAPON_ELITE;
	SET_MODEL(ENT(pev), DESP_MODEL("WModel", "models/w_desperado.mdl"));

	m_iDefaultAmmo = DESP_INT("MaxClip", 7);
	m_flAccuracy = 1.0;
	m_iShotsFired = 0;

	FallInit();
}

void CDesperado::Precache(void)
{
	PRECACHE_MODEL(DESP_MODEL("VModel", "models/v_desperado.mdl"));
	PRECACHE_MODEL(DESP_MODEL("WModel", "models/w_desperado.mdl"));
	PRECACHE_MODEL(DESP_MODEL("PModelM", "models/p_desperado_m.mdl"));
	PRECACHE_MODEL(DESP_MODEL("PModelW", "models/p_desperado_w.mdl"));

	PRECACHE_SOUND(DESP_SND("FireSound", "weapons/dprd-1.wav"));
	PRECACHE_SOUND(DESP_SND("ReloadSound", "weapons/dprd_reload_m.wav"));

	m_iShell = PRECACHE_MODEL("models/pshell.mdl");
	m_usFireDesperado = PRECACHE_EVENT(1, "events/desperado.sc");
}

int CDesperado::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "44magnum";
	p->iMaxAmmo1 = DESP_INT("MaxAmmo", 200);
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = DESP_INT("MaxClip", 7);
	p->iSlot = 1;
	p->iPosition = 5;
	p->iId = m_iId = WEAPON_ELITE;
	p->iFlags = 0;
	p->iWeight = DESP_INT("Weight", ELITE_WEIGHT);

	return 1;
}

BOOL CDesperado::Deploy(void)
{
	ResetRunIdle();
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.01s;

	m_flAccuracy = 1.0f;
	m_iShotsFired = 0;
	m_fMaxSpeed = DESP_FLT("MaxSpeed", 260.0f);

	const char *vModel = DESP_MODEL("VModel", "models/v_desperado.mdl");
	const char *pModelM = DESP_MODEL("PModelM", "models/p_desperado_m.mdl");
	const char *pModelW = DESP_MODEL("PModelW", "models/p_desperado_w.mdl");

	if (!m_iClip && (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] > 0))
	{
		if (pev->iuser1)
		{
			if (DefaultDeploy(vModel, pModelM, DESP_ANIM("ReloadW", ANIM_RELOAD_W), "onehanded", UseDecrement() != FALSE))
			{
				Reload();
				return TRUE;
			}
		}
		else
		{
			if (DefaultDeploy(vModel, pModelW, DESP_ANIM("ReloadM", ANIM_RELOAD_M), "onehanded", UseDecrement() != FALSE))
			{
				Reload();
				return TRUE;
			}
		}
	}


	if (pev->iuser1)
	{
		if (DefaultDeploy(vModel, pModelM, DESP_ANIM("DrawW", ANIM_DRAW_W), "onehanded", UseDecrement() != FALSE))
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			return TRUE;
		}
	}
	else
	{
		if (DefaultDeploy(vModel, pModelW, DESP_ANIM("DrawM", ANIM_DRAW_M), "onehanded", UseDecrement() != FALSE))
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + DESP_T("DeployTime", 0.2f);
			return TRUE;
		}
	}
	return FALSE;
}

void CDesperado::SecondaryAttack(void)
{
	if (m_pPlayer->pev->button & IN_ATTACK)
		return;

	if (pev->iuser1 != 1)
	{
		int j = Q_min(DESP_INT("MaxClip", 7) - m_iClip, m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]);
		m_iClip += j;
		m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] -= j;
		m_flAccuracy = 1;

		SendWeaponAnim(DESP_ANIM("SwabM", ANIM_SWAB_M), UseDecrement() != FALSE);
		pev->iuser1 = 1;
		m_pPlayer->pev->weaponmodel = MAKE_STRING(DESP_MODEL("PModelW", "models/p_desperado_w.mdl"));

		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
		ResetRunIdle();
		return;
	}

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		DesperadoFire(DESP_FLT("SpreadAir", 0.15f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
	else if (m_pPlayer->pev->velocity.Length2D() > 0)
		DesperadoFire(DESP_FLT("SpreadMoving", 0.12f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
	else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		DesperadoFire(DESP_FLT("SpreadDuck", 0.1f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
	else
		DesperadoFire(DESP_FLT("SpreadStanding", 0.11f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
}

void CDesperado::PrimaryAttack(void)
{
	if (m_pPlayer->pev->button & IN_ATTACK2)
		return;

	if (pev->iuser1 != 0)
	{
		int j = Q_min(DESP_INT("MaxClip", 7) - m_iClip, m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]);
		m_iClip += j;
		m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] -= j;
		m_flAccuracy = 1;

		SendWeaponAnim(DESP_ANIM("SwabW", ANIM_SWAB_W), UseDecrement() != FALSE);
		pev->iuser1 = 0;
		m_pPlayer->pev->weaponmodel = MAKE_STRING(DESP_MODEL("PModelM", "models/p_desperado_m.mdl"));

		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("SwabTime", 0.17f);
		ResetRunIdle();
		return;
	}

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		DesperadoFire(DESP_FLT("SpreadAir", 0.15f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
	else if (m_pPlayer->pev->velocity.Length2D() > 0)
		DesperadoFire(DESP_FLT("SpreadMoving", 0.12f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
	else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		DesperadoFire(DESP_FLT("SpreadDuck", 0.1f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
	else
		DesperadoFire(DESP_FLT("SpreadStanding", 0.11f) * (1.0 - m_flAccuracy), FALSE, pev->iuser1);
}

void CDesperado::DesperadoFire(float flSpread, BOOL fUseAutoAim, int iMode)
{
	m_iShotsFired++;
	m_flAccuracy -= (DESP_FLT("AccuracyDecay", 0.3f) - ((gpGlobals->time - m_flLastFire) / 1s)) * DESP_FLT("AccuracyGrow", 0.2f);

	if (m_flAccuracy > DESP_FLT("AccuracyMax", 1.0f))
		m_flAccuracy = DESP_FLT("AccuracyMax", 1.0f);
	else if (m_flAccuracy < DESP_FLT("AccuracyMin", 0.5f))
		m_flAccuracy = DESP_FLT("AccuracyMin", 0.5f);

	m_flLastFire = gpGlobals->time;

	if (m_iClip <= 0)
	{
		if (m_fFireOnEmpty)
		{
			PlayEmptySound();
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("EmptyClickRate", 0.2f);
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("EmptyClickRate", 0.2f);
		}

		return;
	}

	m_iClip--;
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif

	m_pPlayer->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;
	m_pPlayer->m_iWeaponFlash = DIM_GUN_FLASH;

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;

	Vector vecDir = FireBullets3(m_pPlayer->GetGunPosition(), gpGlobals->v_forward, flSpread, DESP_FLT("Range", 8192.0f), DESP_INT("Penetration", 6), BULLET_PLAYER_50AE, GetDamage(), DESP_FLT("RangeModifier", 0.9f), m_pPlayer->pev, TRUE, m_pPlayer->random_seed);

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, ENT(m_pPlayer->pev), m_usFireDesperado, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), FALSE, pev->iuser1);
#ifndef CLIENT_DLL
	if (!m_iClip && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		m_pPlayer->SetSuitUpdate("!HEV_AMO0", FALSE, 0);
#endif
	if (pev->iuser1)
	{
		if (m_iClip <= 0)
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase();
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("EmptyRate", 0.6f);
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("EmptyRate", 0.6f);
		}
		else
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase();
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + DESP_T("PrimaryRate", 0.1f);
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("EmptyRate", 0.6f);
		}
	}
	else
	{
		if (m_iClip <= 0)
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("EmptyRate", 0.6f);
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase();
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("EmptyRate", 0.6f);
		}
		else
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + DESP_T("PrimaryRate", 0.1f);
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase();
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("EmptyRate", 0.6f);
		}
	}

	m_pPlayer->pev->punchangle.x -= DESP_FLT("PunchAngle", 0.33f);
}

void CDesperado::Reload(void)
{

	if (m_flNextPrimaryAttack <= 0.0s && m_flNextSecondaryAttack <= 0.0s)
	{
		if (DefaultReload(DESP_INT("MaxClip", 7), pev->iuser1 ? DESP_ANIM("ReloadW", ANIM_RELOAD_W) : DESP_ANIM("ReloadM", ANIM_RELOAD_M), DESP_T("ReloadTime", 0.47f)))
		{
			ResetRunIdle();
#ifndef CLIENT_DLL
			m_pPlayer->SetAnimation(PLAYER_RELOAD);
#endif
			m_flAccuracy = 1;
			m_iShotsFired = 0;
		}
	}
}

void CDesperado::WeaponIdle(void)
{
	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;
	if (m_flTimeWeaponIdle < UTIL_WeaponTimeBase())
	{
		if (m_pPlayer->pev->button & IN_FORWARD)
		{
			if (pev->iuser2)
			{
				SendWeaponAnim(pev->iuser1 ? DESP_ANIM("RunStartW", ANIM_RUN_START_W) : DESP_ANIM("RunStartM", ANIM_RUN_START_M), UseDecrement() != FALSE);
				pev->iuser2 = 0;
				m_flNextRunIdle = gpGlobals->time;
				m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("RunStartTime", 0.33f);
				return;
			}
			else if (m_flNextRunIdle <= gpGlobals->time)
			{
				SendWeaponAnim(pev->iuser1 ? DESP_ANIM("RunIdleW", ANIM_RUN_IDLE_W) : DESP_ANIM("RunIdleM", ANIM_RUN_IDLE_M), UseDecrement() != FALSE);
				m_flNextRunIdle = gpGlobals->time;	// RunIdleTime 已废弃，固定 0（交给模型 loop）
			}
			m_flNextRunEnd = gpGlobals->time;
		}
		else
		{
			if (!pev->iuser2)
			{
				SendWeaponAnim(pev->iuser1 ? DESP_ANIM("RunEndW", ANIM_RUN_END_W) : DESP_ANIM("RunEndM", ANIM_RUN_END_M), UseDecrement() != FALSE);
				pev->iuser2 = 1;
				m_flNextRunEnd = gpGlobals->time;
				m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + DESP_T("RunEndTime", 0.3f);
				return;
			}
			else if( m_flNextRunEnd<= gpGlobals->time)
			{
				SendWeaponAnim(pev->iuser1 ? DESP_ANIM("IdleW", ANIM_IDLE_W) : DESP_ANIM("IdleM", ANIM_IDLE_M), UseDecrement() != FALSE);
				m_flNextRunEnd = gpGlobals->time + DESP_T("IdleTime", 3.0f);
			}
			m_flNextRunIdle = gpGlobals->time;
		}
	}
}

void CDesperado::ResetRunIdle()
{
	pev->iuser2 = 1;
	m_flNextRunIdle = m_flNextRunEnd = gpGlobals->time;
}

float CDesperado::GetMaxSpeed()
{
	return DESP_FLT("MaxSpeed", 260.0f);
}

int CDesperado::GetDamage() const
{
	int iDamage = DESP_INT("Damage", 40);
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		iDamage = DESP_INT("DamageZB", 95);
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		iDamage = DESP_INT("DamageZB", 95);
#endif
	return iDamage;
}

}
