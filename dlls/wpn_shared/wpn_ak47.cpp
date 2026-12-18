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
#include "wpn_ak47.h"

// 配置表：scripts/weapon_ak47.txt（键名和 M4A1 完全一致）
static const char *s_pszCfg = "weapon_ak47";

#define ACFG_Str(key, def)		MCFG_Str(s_pszCfg, key, def)
#define ACFG_Int(key, def)		MCFG_Int(s_pszCfg, key, def)
#define ACFG_Float(key, def)	MCFG_Float(s_pszCfg, key, def)

#define A_Time(key, def)	(ACFG_Float(key, def) > 0.0f ? ACFG_Float(key, def) : (float)(def))

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

enum ak47_e
{
	AK47_IDLE1,
	AK47_RELOAD,
	AK47_DRAW,
	AK47_SHOOT1,
	AK47_SHOOT2,
	AK47_SHOOT3
};

LINK_ENTITY_TO_CLASS(weapon_ak47, CAK47)

float CAK47::GetMaxSpeed(void)
{
	// 持枪移速：读 txt 的 WalkSpeed，没写就沿用原版该枪的移速
	const float flSpeed = ACFG_Float("WalkSpeed", AK47_MAX_SPEED);

	return flSpeed > 0.0f ? flSpeed : AK47_MAX_SPEED;
}

void CAK47::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_ak47");

	Precache();
	m_iId = WEAPON_AK47;
	SET_MODEL(ENT(pev), (char *)ACFG_Str("WModel", "models/w_ak47.mdl"));

	m_iDefaultAmmo = ACFG_Int("Amount", ACFG_Int("MaxAmmo", 9999));	// 出生弹药总量：Amount 优先，没写就用 MaxAmmo
	m_flAccuracy = ACFG_Float("AccuracyBase", 0.2f);
	m_iShotsFired = 0;
	m_flNextRunIdle = gpGlobals->time;
	m_bTxtStopDone = false;

	FallInit();
}

void CAK47::Precache(void)
{
	PRECACHE_MODEL((char *)ACFG_Str("VModel", "models/v_ak47.mdl"));
	PRECACHE_MODEL((char *)ACFG_Str("PModel", "models/p_ak47.mdl"));
	PRECACHE_MODEL((char *)ACFG_Str("WModel", "models/w_ak47.mdl"));

	PRECACHE_SOUND((char *)MCFG_Path(ACFG_Str("FireSound", "weapons/ak47-1.wav")));
	PRECACHE_SOUND("weapons/ak47_clipout.wav");
	PRECACHE_SOUND("weapons/ak47_clipin.wav");
	PRECACHE_SOUND("weapons/ak47_boltpull.wav");

	m_iShell = PRECACHE_MODEL((char *)ACFG_Str("ShellModel", "models/rshell.mdl"));
	m_usFireAK47 = PRECACHE_EVENT(1, (char *)ACFG_Str("EventFile", "events/ak47.sc"));
}

int CAK47::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "762Nato";
	p->iMaxAmmo1 = ACFG_Int("MaxAmmo", 9999);	// 备弹上限由 txt 的 MaxAmmo 决定，默认基本无限制
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = ACFG_Int("Clip", AK47_MAX_CLIP);
	p->iSlot = 0;
	p->iPosition = 1;
	p->iId = m_iId = WEAPON_AK47;
	p->iFlags = 0;
	p->iWeight = ACFG_Int("Weight", AK47_WEIGHT);

	return 1;
}

BOOL CAK47::Deploy(void)
{
#ifndef CLIENT_DLL
	if (m_pPlayer->IsAlive())
		CheckWeapon(m_pPlayer, this);
#endif
	m_flAccuracy = ACFG_Float("AccuracyBase", 0.2f);
	m_iShotsFired = 0;
	iShellOn = 1;
	m_flNextCfgInspect = gpGlobals->time + duration_t(A_Time("InspectReadyTime", 0.75f));

	const float flDrawTime = A_Time("DrawAnimTime", 0.75f);

	// 公用 run 复位：切枪回来还在移动也能立刻接跑动帧
	m_bTxtStopDone = false;
	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	const BOOL bDeployed = DefaultDeploy((char *)ACFG_Str("VModel", "models/v_ak47.mdl"),
	                                     (char *)ACFG_Str("PModel", "models/p_ak47.mdl"),
	                                     ACFG_Int("DrawAnim", AK47_DRAW),
	                                     ACFG_Str("AnimExt", "ak47"), UseDecrement() != FALSE);

	if (bDeployed)
	{
		// 抬枪期间能不能开火由 txt 的 DrawAnimTime 决定（DefaultDeploy 里原本写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CAK47::PrimaryAttack(void)
{
	const duration_t flCycleTime = duration_t(A_Time("ShootCycle", 0.0955f));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		AK47Fire(ACFG_Float("SpreadNotOnGround", 0.04f) + ACFG_Float("AccuracyNotOnGround", 0.4f) * m_flAccuracy, flCycleTime, FALSE);
	else if (m_pPlayer->pev->velocity.Length2D() > 140)
		AK47Fire(ACFG_Float("SpreadWalking", 0.04f) + ACFG_Float("AccuracyWalking", 0.07f) * m_flAccuracy, flCycleTime, FALSE);
	else
		AK47Fire(ACFG_Float("BulletSpread", 0.0275f), flCycleTime, FALSE);
}

void CAK47::AK47Fire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	m_bDelayFire = true;
	m_iShotsFired++;

	// 扫射判定：按住后的第一发走单点帧组（3/4/5），第二发起走 SweepAnim（8/9/10）
	const bool bSweepShot = WpnBeginShot(this, A_Time("FireAnimTime", 0.9f));
	m_flNextRunIdle = m_flTxtFireLock;	// 开火动作硬锁：期间蹲/跳/跑动都不许抢帧

	{
		const float flFactor = ACFG_Float("AccuracyFactor", 200.0f);
		const float flAdd = ACFG_Float("AccuracyAdd", 0.35f);
		const float flMax = ACFG_Float("AccuracyMax", 1.25f);

		m_flAccuracy = ((float)(m_iShotsFired * m_iShotsFired * m_iShotsFired) / flFactor) + flAdd;

		if (m_flAccuracy > flMax)
			m_flAccuracy = flMax;
	}

	if (m_iClip <= 0)
	{
		// 一梭子打空：先补 11 号收枪，再换弹
		if (WpnEmptyClipStop(this, s_pszCfg))
			return;

		if (m_pPlayer->ammo_762nato > 0)
		{
			const duration_t flReloadTime = duration_t(A_Time("ReloadTime", 2.45f));
			Reload();
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
			return;
		}

		// 弹匣、备弹全空：只出空枪音效，不发动作
		m_bTxtStopPending = false;
		m_bTxtAttackHeld = false;
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.2s;
		return;
	}

	m_iClip--;
	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread, 8192,
			ACFG_Int("Penetration", 2), BULLET_PLAYER_762MM, GetDamage(),
			ACFG_Float("RangeModifier", 0.98f), m_pPlayer->pev, FALSE, m_pPlayer->random_seed);

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireAK47, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), bSweepShot ? 1 : 0, FALSE);

	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;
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
	m_flNextCfgInspect = gpGlobals->time;
	pev->iuser2 = 1;	// 开火打断跑动帧

	{
		float flKick[7];
		const char *pszKick;
		const float *pDef;

		static const float flDefWalk[7] = { 1.5f, 0.45f, 0.225f, 0.05f, 6.5f, 2.5f, 7.0f };
		static const float flDefAir[7] = { 2.0f, 1.0f, 0.5f, 0.35f, 9.0f, 6.0f, 5.0f };
		static const float flDefDuck[7] = { 0.9f, 0.35f, 0.15f, 0.025f, 5.5f, 1.5f, 9.0f };
		static const float flDefStand[7] = { 1.0f, 0.375f, 0.175f, 0.0375f, 5.75f, 1.75f, 8.0f };

		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			pszKick = "KickBackWalking";
			pDef = flDefWalk;
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			pszKick = "KickBackNotOnGround";
			pDef = flDefAir;
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			pszKick = "KickBackDucking";
			pDef = flDefDuck;
		}
		else
		{
			pszKick = "KickBackDefault";
			pDef = flDefStand;
		}

		float flVals[7];
		// 后坐继续走公用 CBasePlayerWeapon::KickBack()，txt 写了 7 个数才覆盖
		int iCount = MCFG_List(s_pszCfg, pszKick, "", flVals, 7);
		for (int i = 0; i < 7; i++)
			flKick[i] = (iCount >= 7) ? flVals[i] : pDef[i];

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}
}

void CAK47::Reload(void)
{
	if (m_pPlayer->ammo_762nato <= 0)
		return;
	const duration_t flReloadTime = duration_t(A_Time("ReloadTime", 2.45f));
	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	m_bTxtStopPending = false;	// 换弹不再补收枪帧
	m_flNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;	// 换弹期间 run 不接管

	if (DefaultReload(ACFG_Int("Clip", AK47_MAX_CLIP), ACFG_Int("ReloadAnim", AK47_RELOAD), flReloadTime))
	{
#ifndef CLIENT_DLL
		m_pPlayer->SetAnimation(PLAYER_RELOAD);
		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = 1.9s;
			m_flTimeWeaponIdle = flReloadTime + 0.5s;
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
#endif
		m_flAccuracy = ACFG_Float("AccuracyBase", 0.2f);
		m_iShotsFired = 0;
		m_bDelayFire = false;
	}
}

void CAK47::WeaponIdle(void)
{
	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 松手补 11 / 跑动帧：判定放在待机计时之前，否则永远走不到
	const bool bAttackDown = (m_pPlayer->pev->button & IN_ATTACK) != 0;

	if (!bAttackDown)
	{
		m_bTxtAttackHeld = false;	// 松手：下一次按住算单点，不算扫射
		m_bTxtStopDone = false;		// 松手了，下一次按住可以重新补收枪帧
	}

	// 扫射结束补一帧 11 号收枪动作（同一次按住只补一次）
	if (m_bTxtStopPending && !m_bTxtStopDone && !bAttackDown)
	{
		const float flStopTime = A_Time("StopAnimTime", 0.35f);

		SendWeaponAnim(ACFG_Int("StopAnim", 11), UseDecrement() != FALSE);

		m_bTxtStopPending = false;
		m_bTxtAttackHeld = false;
		m_bTxtStopDone = true;
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
		return;
	}

	// 公用 run：跑动帧 / 蹲跳拦截 / 动作锁，全在 wpn_run.cpp
	if (HandleWeaponRunIdle(this, s_pszCfg, ACFG_Int("IdleAnim", AK47_IDLE1), m_flNextRunIdle,
			ACFG_Int("RunIdleAnim", 0)))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(A_Time("IdleTime", 20.0f));
	SendWeaponAnim(ACFG_Int("IdleAnim", AK47_IDLE1), UseDecrement() != FALSE);
}

float CAK47::GetDamage() const
{
	float flDamage = ACFG_Float("Damage", 36.0f);
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = ACFG_Float("DamageZB", 42.0f);
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = ACFG_Float("DamageZB", 42.0f);
#endif
	return flDamage;
}

void CAK47::Inspect()
{
#ifndef CLIENT_DLL
	if (m_fInReload)
		return;

	// 公用检视：动作帧、时长、随机、开关全读 weapon_ak47.txt
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	// 真播了检视才补 run 锁：检视期间不许跑动/待机抢帧
	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}
} // namespace cl/sv
