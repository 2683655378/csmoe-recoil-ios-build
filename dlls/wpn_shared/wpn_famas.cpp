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
#include "moe_cfg.h"
#include "wpn_run.h"
#include "wpn_txtfire.h"
#include "wpn_famas.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ============================================================================
// FAMAS 配置表：scripts/weapon_famas.txt（键名与 M4A1 / AK47 一致）
// 没有这个 txt 时这把枪整个不可用（不能掏出、不能开火、不能换弹）
// ============================================================================
static const char *s_pszCfg = "weapon_famas";

#define FCFG_Str(key, def)		MCFG_Str(s_pszCfg, key, def)
#define FCFG_Int(key, def)		MCFG_Int(s_pszCfg, key, def)
#define FCFG_Float(key, def)	MCFG_Float(s_pszCfg, key, def)

static bool FAMAS_HasCfg()
{
	static int iState = -1;

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float FAMAS_Time(const char *pszKey, float flDef)
{
	float flValue = FCFG_Float(pszKey, flDef);

	if (flValue <= 0.0f)
		flValue = flDef;
	return flValue;
}

static void FAMAS_GetKick(const char *pszKey, float *pOut, const float *pDefaults)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : pDefaults[i];
}

enum famas_e
{
	FAMAS_IDLE1,	// 0
	FAMAS_RELOAD,	// 1
	FAMAS_DRAW,	// 2
	FAMAS_SHOOT1,	// 3
	FAMAS_SHOOT2,	// 4
	FAMAS_SHOOT3	// 5
};

LINK_ENTITY_TO_CLASS(weapon_famas, CFamas)

float CFamas::GetMaxSpeed(void)
{
	// 持枪移速：读 txt 的 WalkSpeed，没写就沿用原版
	const float flSpeed = FCFG_Float("WalkSpeed", FAMAS_MAX_SPEED);

	return flSpeed > 0.0f ? flSpeed : FAMAS_MAX_SPEED;
}

void CFamas::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_famas");

	Precache();
	m_iId = WEAPON_FAMAS;
	SET_MODEL(ENT(pev), (char *)MCFG_Path(FCFG_Str("WModel", "models/w_famas.mdl")));

	m_iDefaultAmmo = FCFG_Int("Amount", FAMAS_DEFAULT_GIVE);
	m_iFamasShotsFired = 0;
	m_flFamasShoot = invalid_time_point;
	m_flAccuracy = FCFG_Float("AccuracyBase", 0.2f);
	pev->iuser2 = 1;	// run 状态复位：1 = 静止待机

	FallInit();
}

void CFamas::Precache(void)
{
	PRECACHE_MODEL((char *)MCFG_Path(FCFG_Str("VModel", "models/v_famas.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(FCFG_Str("PModel", "models/p_famas.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(FCFG_Str("WModel", "models/w_famas.mdl")));

	PRECACHE_SOUND((char *)MCFG_Path(FCFG_Str("FireSound", "weapons/famas-1.wav")));
	PRECACHE_SOUND((char *)MCFG_Path(FCFG_Str("FireSound2", "weapons/famas-2.wav")));
	PRECACHE_SOUND("weapons/famas_clipout.wav");
	PRECACHE_SOUND("weapons/famas_clipin.wav");
	PRECACHE_SOUND("weapons/famas_boltpull.wav");
	PRECACHE_SOUND("weapons/famas_boltslap.wav");
	PRECACHE_SOUND("weapons/famas_forearm.wav");
	PRECACHE_SOUND("weapons/famas-burst.wav");

	m_iShell = PRECACHE_MODEL((char *)MCFG_Path(FCFG_Str("ShellModel", "models/rshell.mdl")));
	m_usFireFamas = PRECACHE_EVENT(1, (char *)FCFG_Str("EventFile", "events/famas.sc"));
}

int CFamas::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "556Nato";
	p->iMaxAmmo1 = FCFG_Int("MaxAmmo", MAX_AMMO_556NATO);
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = FCFG_Int("Clip", FAMAS_MAX_CLIP);
	p->iSlot = 0;
	p->iPosition = 18;
	p->iId = m_iId = WEAPON_FAMAS;
	p->iFlags = 0;
	p->iWeight = FCFG_Int("Weight", FAMAS_WEIGHT);

	return 1;
}

BOOL CFamas::Deploy(void)
{
	if (!FAMAS_HasCfg())
		return FALSE;

#ifndef CLIENT_DLL
	if (m_pPlayer->IsAlive())
		CheckWeapon(m_pPlayer, this);
#endif
	m_iShotsFired = 0;
	m_iFamasShotsFired = 0;
	m_flFamasShoot = invalid_time_point;
	m_flAccuracy = FCFG_Float("AccuracyBase", 0.2f);
	iShellOn = 1;
	m_flNextCfgInspect = gpGlobals->time + duration_t(FAMAS_Time("InspectReadyTime", 0.75f));

	const float flDrawTime = FAMAS_Time("DrawAnimTime", 0.75f);

	WpnResetRun(this, flDrawTime);

	const BOOL bDeployed = DefaultDeploy((char *)MCFG_Path(FCFG_Str("VModel", "models/v_famas.mdl")),
		(char *)MCFG_Path(FCFG_Str("PModel", "models/p_famas.mdl")),
		FCFG_Int("DrawAnim", FAMAS_DRAW), "carbine", UseDecrement() != FALSE);

	if (bDeployed)
	{
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CFamas::SecondaryAttack(void)
{
	if (!FAMAS_HasCfg())
		return;

	// 三连发切换由 txt 的 BurstEnabled 决定
	if (FCFG_Int("BurstEnabled", 1) <= 0)
		return;

	if (m_iWeaponState & WPNSTATE_FAMAS_BURST_MODE)
	{
		ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#Switch_To_FullAuto");
		m_iWeaponState &= ~WPNSTATE_FAMAS_BURST_MODE;
	}
	else
	{
		ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#Switch_To_BurstFire");
		m_iWeaponState |= WPNSTATE_FAMAS_BURST_MODE;
	}

	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.3s;
}

void CFamas::PrimaryAttack(void)
{
	if (!FAMAS_HasCfg())
		return;

	if (m_pPlayer->pev->waterlevel == 3)
	{
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.15s;
		return;
	}

	const BOOL bBurstMode = FBitSet(m_iWeaponState, WPNSTATE_FAMAS_BURST_MODE) ? TRUE : FALSE;

	const float flBase = FCFG_Float("SpreadBase", 0.03f);
	const float flAccuracy = m_flAccuracy;
	const float flRunSpeed = FCFG_Float("RunSpeedThreshold", 140.0f);
	const duration_t flCycleTime = duration_t(FAMAS_Time("ShootCycle", 0.0825f));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		FamasFire(flBase + FCFG_Float("SpreadAirAdd", 0.3f) * flAccuracy, flCycleTime, FALSE, bBurstMode);
	else if (m_pPlayer->pev->velocity.Length2D() > flRunSpeed)
		FamasFire(flBase + FCFG_Float("SpreadRunAdd", 0.07f) * flAccuracy, flCycleTime, FALSE, bBurstMode);
	else
		FamasFire(FCFG_Float("SpreadStandFactor", 0.02f) * flAccuracy, flCycleTime, FALSE, bBurstMode);
}

void CFamas::FamasFire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim, BOOL bFireBurst)
{
	bool bSweepShot = WpnBeginShot(this, FAMAS_Time("FireAnimTime", 1.1f));

	if (bFireBurst != FALSE)
	{
		// 三连发：三发都只用 3/4/5 这一组，不接扫射组、也不补 11 收枪帧
		bSweepShot = false;
		m_bTxtStopPending = false;

		m_iFamasShotsFired = 0;
		flCycleTime = duration_t(FAMAS_Time("BurstCycle", 0.55f));
	}
	else
		flSpread += FCFG_Float("SpreadPenalty", 0.01f);

	m_bDelayFire = true;
	m_iShotsFired++;

	// 精度累积：发数^3 / AccuracyFactor + AccuracyAdd，上限 AccuracyMax
	{
		float flFactor = FCFG_Float("AccuracyFactor", 215.0f);
		const float flAdd = FCFG_Float("AccuracyAdd", 0.3f);
		const float flMax = FCFG_Float("AccuracyMax", 1.0f);

		if (flFactor <= 0.0f)
			flFactor = 215.0f;

		m_flAccuracy = ((float)(m_iShotsFired * m_iShotsFired * m_iShotsFired) / flFactor) + flAdd;

		if (m_flAccuracy > flMax)
			m_flAccuracy = flMax;
	}

	if (m_iClip <= 0)
	{
		// 一梭子打空：先补 11 号收枪，再换弹
		if (WpnEmptyClipStop(this, s_pszCfg))
			return;

		if (m_pPlayer->ammo_556nato > 0)
		{
			const duration_t flReloadTime = duration_t(FAMAS_Time("ReloadTime", 3.3f));
			Reload();
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
			return;
		}

		m_bTxtStopPending = false;
		m_bTxtAttackHeld = false;
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + flCycleTime;
		return;
	}

	m_iClip--;
	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread,
		FCFG_Float("Range", 8192.0f), FCFG_Int("Penetration", 2), BULLET_PLAYER_556MM,
		GetDamage(), FCFG_Float("RangeModifier", FAMAS_RANGE_MODIFER),
		m_pPlayer->pev, FALSE, m_pPlayer->random_seed);

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireFamas, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 10000000), (int)(m_pPlayer->pev->punchangle.y * 10000000), bSweepShot ? 1 : 0, FALSE);

	// 打空弹匣这一发：还有备弹 → 间隔 0，并且直接进换弹（不再等收枪帧 / 空枪提示）；
	// 备弹也空 → 回到 ShootCycle，维持正常拉栓节奏
	duration_t flRealCycle = flCycleTime;
	if (m_iClip <= 0 && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] > 0)
	{
		flRealCycle = 0s;
		m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flRealCycle;
	}
	else
	{
		m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flRealCycle;
	}

#ifndef CLIENT_DLL
	if (!m_iClip && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		m_pPlayer->SetSuitUpdate("!HEV_AMO0", FALSE, 0);
#endif

	const float flFireAnim = FAMAS_Time("FireAnimTime", 1.1f);

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	// 开火动作是客户端事件直接改视图模型序列发的，服务端 pev->weaponanim 不会变，
	// 不把 iuser2 打回 1 就会一直以为「跑动帧还在播」，动作结束后永远不补发 run
	pev->iuser2 = 1;

	m_flNextCfgInspect = gpGlobals->time;

	// 后坐力：四档 KickBack 全部在 txt 里
	{
		float flKick[7];

		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			const float flDef[7] = { 1, 0.45, 0.275, 0.05, 4, 2.5, 7 };
			FAMAS_GetKick("KickBackWalking", flKick, flDef);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			const float flDef[7] = { 1.25, 0.45, 0.22, 0.18, 5.5, 4, 5 };
			FAMAS_GetKick("KickBackNotOnGround", flKick, flDef);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			const float flDef[7] = { 0.575, 0.325, 0.2, 0.011, 3.25, 2, 8 };
			FAMAS_GetKick("KickBackDucking", flKick, flDef);
		}
		else
		{
			const float flDef[7] = { 0.625, 0.375, 0.25, 0.0125, 3.5, 2.25, 8 };
			FAMAS_GetKick("KickBackDefault", flKick, flDef);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}

	if (bFireBurst != FALSE)
	{
		m_fBurstSpread = flSpread;
		m_iFamasShotsFired++;
		m_flFamasShoot = gpGlobals->time + duration_t(FAMAS_Time("BurstInterval", 0.05f));

		// 三连发不补 11，这里只维持「扳机还按着」的标记
		m_bTxtAttackHeld = true;
	}
}

float CFamas::GetDamage() const
{
	const bool bBurst = (m_iWeaponState & WPNSTATE_FAMAS_BURST_MODE) ? true : false;

	float flDamage = FCFG_Float(bBurst ? "DamageBurst" : "Damage", bBurst ? FAMAS_DAMAGE_BURST : FAMAS_DAMAGE);

#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB || g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = FCFG_Float("DamageZB", flDamage);
#endif
	return flDamage;
}

void CFamas::Reload(void)
{
	if (!FAMAS_HasCfg())
		return;

	if (m_pPlayer->ammo_556nato <= 0)
		return;

	const duration_t flReloadTime = duration_t(FAMAS_Time("ReloadTime", 3.3f));

	// 换弹开始：扫射/收枪状态一并用掉，换弹期间 WeaponIdle 不会再补 11
	WpnResetRun(this, FAMAS_Time("ReloadTime", 3.3f));

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;
	if (DefaultReload(FCFG_Int("Clip", FAMAS_MAX_CLIP), FCFG_Int("ReloadAnim", FAMAS_RELOAD), flReloadTime))
	{
#ifndef CLIENT_DLL
		m_pPlayer->SetAnimation(PLAYER_RELOAD);
		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = flReloadTime;
			m_flTimeWeaponIdle = flReloadTime + 0.5s;
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
#endif
		m_flAccuracy = FCFG_Float("AccuracyBase", 0.2f);
		m_iShotsFired = 0;
		m_bDelayFire = false;
		m_flTxtNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;
	}
}

void CFamas::WeaponIdle(void)
{
	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 公用 run：松手补 11 号收枪帧 / 跑动帧 / 蹲跳拦截 / 动作锁，全在 wpn_txtfire.cpp
	if (WpnIdleRun(this, s_pszCfg, FCFG_Int("IdleAnim", FAMAS_IDLE1), FCFG_Int("RunIdleAnim", 0)))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(FAMAS_Time("IdleTime", 20.0f));
	SendWeaponAnim(FCFG_Int("IdleAnim", FAMAS_IDLE1), UseDecrement() != FALSE);
}

void CFamas::Inspect(void)
{
#ifndef CLIENT_DLL
	if (!FAMAS_HasCfg())
		return;

	if (m_fInReload)
		return;

	// 通用检视：读 txt 的 InspectEnabled / InspectAnim{...} / InspectTime{...} / InspectRandom
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	if (m_flNextCfgInspect > flBefore)
		m_flTxtNextRunIdle = m_flNextCfgInspect;
#endif
}

}
