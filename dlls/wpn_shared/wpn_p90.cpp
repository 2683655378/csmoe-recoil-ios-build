/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
****/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "moe_cfg.h"
#include "wpn_run.h"
#include "wpn_p90.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// 配置表：scripts/weapon_p90.txt（键名与 M4A1 一致）
// 没有这个 txt 时整把枪不可用（不能掏出、不能开火、不能换弹）
static const char *s_pszCfg = "weapon_p90";

#define CFG_Str(key, def)		MCFG_Str(s_pszCfg, key, def)
#define CFG_Int(key, def)		MCFG_Int(s_pszCfg, key, def)
#define CFG_Float(key, def)		MCFG_Float(s_pszCfg, key, def)

enum p90_e
{
	P90_IDLE1,		// 0
	P90_RELOAD,	// 1
	P90_DRAW,		// 2
	P90_SHOOT1,	// 3
	P90_SHOOT2,	// 4
	P90_SHOOT3	// 5
};

static bool P90_HasCfg()
{
	static int iState = -1;

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float P90_Time(const char *pszKey, float flDef)
{
	float flValue = CFG_Float(pszKey, flDef);

	if (flValue <= 0.0f)
		flValue = flDef;
	return flValue;
}

static void P90_GetKick(const char *pszKey, float *pOut, const float *pDefaults)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : pDefaults[i];
}

LINK_ENTITY_TO_CLASS(weapon_p90, CP90)

float CP90::GetMaxSpeed(void)
{
	// 持枪移速：读 txt 的 WalkSpeed，没写就沿用原版该枪的移速
	const float flSpeed = CFG_Float("WalkSpeed", P90_MAX_SPEED);

	return flSpeed > 0.0f ? flSpeed : P90_MAX_SPEED;
}

void CP90::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_p90");

	Precache();
	m_iId = WEAPON_P90;
	SET_MODEL(ENT(pev), (char *)MCFG_Path(CFG_Str("WModel", "models/w_p90.mdl")));

	m_iDefaultAmmo = CFG_Int("Amount", CFG_Int("MaxAmmo", 9999));	// 出生弹药总量：Amount 优先，没写就用 MaxAmmo
	m_flAccuracy = CFG_Float("AccuracyBase", 0.2f);
	m_iShotsFired = 0;
	m_bDelayFire = true;

	pev->iuser2 = 1;
	m_flNextRunIdle = gpGlobals->time;
	m_flNextFireLock = gpGlobals->time;
	m_bAttackHeld = false;
	m_bStopFirePending = false;
	m_bStopAnimDone = false;

	FallInit();
}

void CP90::Precache(void)
{
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("VModel", "models/v_p90.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("PModel", "models/p_p90.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("WModel", "models/w_p90.mdl")));

	PRECACHE_SOUND((char *)MCFG_Path(CFG_Str("FireSound", "weapons/p90-1.wav")));

	m_iShell = PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("ShellModel", "models/rshell.mdl")));
	m_usFireP90 = PRECACHE_EVENT(1, (char *)CFG_Str("EventFile", "events/p90.sc"));
}

int CP90::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "57mm";
	p->iMaxAmmo1 = CFG_Int("MaxAmmo", 9999);	// 备弹上限由 txt 的 MaxAmmo 决定，默认基本无限制
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = CFG_Int("Clip", P90_MAX_CLIP);
	p->iSlot = 0;
	p->iPosition = 8;
	p->iId = m_iId = WEAPON_P90;
	p->iFlags = 0;
	p->iWeight = CFG_Int("Weight", P90_WEIGHT);

	return 1;
}

BOOL CP90::Deploy(void)
{
#ifndef CLIENT_DLL
	if (m_pPlayer->IsAlive())
		CheckWeapon(m_pPlayer, this);
#endif
	m_bDelayFire = true;
	iShellOn = 1;
	m_bStopFirePending = false;
	m_bStopAnimDone = false;
	m_flAccuracy = CFG_Float("AccuracyBase", 0.2f);
	m_iShotsFired = 0;
	if (!P90_HasCfg())
		return FALSE;

	m_flNextCfgInspect = gpGlobals->time + duration_t(P90_Time("InspectReadyTime", 0.75f));

	const float flDrawTime = P90_Time("DrawAnimTime", 0.75f);

	m_bAttackHeld = false;
	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	BOOL bDeployed = DefaultDeploy((char *)MCFG_Path(CFG_Str("VModel", "models/v_p90.mdl")),
	                               (char *)MCFG_Path(CFG_Str("PModel", "models/p_p90.mdl")),
	                               CFG_Int("DrawAnim", P90_DRAW), "carbine", UseDecrement() != FALSE);

	if (bDeployed)
	{
		// 抬枪期间能不能开火/换枪，由 txt 的 DrawAnimTime 决定（DefaultDeploy 里原本写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CP90::SecondaryAttack(void)
{
}

void CP90::PrimaryAttack(void)
{
	if (!P90_HasCfg())
		return;

	const float flAccuracy = m_flAccuracy;

	const float flSpreadGround = CFG_Float("BulletSpread", 0.045f) * flAccuracy;
	const float flSpreadWalking = CFG_Float("BulletSpreadWalking", CFG_Float("BulletSpread", 0.045f)) * flAccuracy;
	const float flSpreadAir = CFG_Float("BulletSpreadAir", 0.3f) * flAccuracy;

	const duration_t flCycleTime = duration_t(P90_Time("ShootCycle", 0.066f));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		P90Fire(flSpreadAir, flCycleTime, FALSE);
	else if (m_pPlayer->pev->velocity.Length2D() > 170)
		P90Fire(flSpreadWalking, flCycleTime, FALSE);
	else
		P90Fire(flSpreadGround, flCycleTime, FALSE);
}

void CP90::P90Fire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	m_bDelayFire = true;
	m_iShotsFired++;

	const bool bSweepShot = m_bAttackHeld;
	if (bSweepShot)
		m_bStopFirePending = true;

	m_bAttackHeld = true;

	{
		const float flFactor = CFG_Float("AccuracyFactor", (float)175);
		const float flAdd = CFG_Float("AccuracyAdd", 0.45f);
		const float flMax = CFG_Float("AccuracyMax", 1.0f);

		m_flAccuracy = (flFactor > 0.0f)
			? ((float)(m_iShotsFired * m_iShotsFired * m_iShotsFired) / flFactor) + flAdd
			: flAdd;

		if (m_flAccuracy > flMax)
			m_flAccuracy = flMax;
	}

	if (m_iClip <= 0)
	{
		if (m_bStopFirePending && !m_bStopAnimDone)
		{
			const float flStopTime = P90_Time("StopAnimTime", 0.35f);

			SendWeaponAnim(CFG_Int("StopAnim", 11), UseDecrement() != FALSE);

			m_bStopFirePending = false;
			m_bAttackHeld = false;
			m_bStopAnimDone = true;
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			return;
		}

		if (!m_fInReload && m_pPlayer->ammo_57mm > 0)
		{
			const duration_t flReloadTime = duration_t(P90_Time("ReloadTime", 3.4f));

			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
			Reload();
			return;
		}

		m_bStopFirePending = false;
		m_bAttackHeld = false;
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.2s;

		return;
	}

	m_iClip--;
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;

	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecDir;

	// 生化模式（ZB/ZBS）伤害也走 txt：DamageZB，默认值同普通模式
	float flDamage = CFG_Int("Damage", 21);
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = CFG_Int("DamageZB", 21);
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = CFG_Int("DamageZB", 21);
#endif

	vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread, 8192,
		CFG_Int("Penetration", 1), BULLET_PLAYER_57MM,
		flDamage, CFG_Float("RangeModifier", 0.885f),
		m_pPlayer->pev, FALSE, m_pPlayer->random_seed);

	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireP90, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), bSweepShot ? 1 : 0, FALSE);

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

	const float flFireAnim = P90_Time("FireAnimTime", 0.7f);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;
	m_flNextCfgInspect = gpGlobals->time;
	pev->iuser2 = 1;

	{
		float flKick[7];

		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			const float flDef[7] = { 0.9, 0.45, 0.35, 0.04, 5.25, 3.5, 4 };
			P90_GetKick("KickBackWalking", flKick, flDef);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			const float flDef[7] = { 0.45, 0.3, 0.2, 0.0275, 4.0, 2.25, 7 };
			P90_GetKick("KickBackNotOnGround", flKick, flDef);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			const float flDef[7] = { 0.275, 0.2, 0.125, 0.02, 3.0, 1.0, 9 };
			P90_GetKick("KickBackDucking", flKick, flDef);
		}
		else
		{
			const float flDef[7] = { 0.3, 0.225, 0.125, 0.02, 3.25, 1.25, 8 };
			P90_GetKick("KickBackDefault", flKick, flDef);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}
}

void CP90::Reload(void)
{
	if (!P90_HasCfg())
		return;

	if (m_pPlayer->ammo_57mm <= 0)
		return;

	const duration_t flReloadTime = duration_t(P90_Time("ReloadTime", 3.4f));
	const int iClip = CFG_Int("Clip", P90_MAX_CLIP);

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	if (DefaultReload(iClip, CFG_Int("ReloadAnim", P90_RELOAD), flReloadTime))
	{
#ifndef CLIENT_DLL
		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = flReloadTime;
			m_flTimeWeaponIdle = flReloadTime + 0.5s;
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
		m_pPlayer->SetAnimation(PLAYER_RELOAD);
#endif
		m_flAccuracy = CFG_Float("AccuracyBase", 0.2f);
		m_iShotsFired = 0;
		m_bDelayFire = false;
		m_bStopFirePending = false;

		m_flNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;
	}
}

void CP90::WeaponIdle(void)
{
	if (!(m_pPlayer->pev->button & IN_ATTACK))
	{
		m_bAttackHeld = false;
		m_bStopAnimDone = false;
	}

	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	if (m_iClip <= 0 && m_pPlayer->ammo_57mm <= 0)
		m_bStopFirePending = false;

	if (m_bStopFirePending && !m_bStopAnimDone
			&& !(m_pPlayer->pev->button & IN_ATTACK))
	{
		const float flStopTime = P90_Time("StopAnimTime", 0.35f);

		SendWeaponAnim(CFG_Int("StopAnim", 11), UseDecrement() != FALSE);

		m_bStopFirePending = false;
		m_bStopAnimDone = true;
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
		return;
	}

	if (HandleWeaponRunIdle(this, s_pszCfg, CFG_Int("IdleAnim", P90_IDLE1),
			m_flNextRunIdle, CFG_Int("RunIdleAnim", 0),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(P90_Time("IdleTime", 20.0f));
	SendWeaponAnim(CFG_Int("IdleAnim", P90_IDLE1), UseDecrement() != FALSE);
}

void CP90::Inspect()
{
#ifndef CLIENT_DLL
	if (m_fInReload)
		return;

	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}

}
