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
#include "wpn_tmp.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// 配置表：scripts/weapon_tmp.txt（键名与 M4A1 一致）
// 没有这个 txt 时整把枪不可用（不能掏出、不能开火、不能换弹）
static const char *s_pszCfg = "weapon_tmp";

#define CFG_Str(key, def)		MCFG_Str(s_pszCfg, key, def)
#define CFG_Int(key, def)		MCFG_Int(s_pszCfg, key, def)
#define CFG_Float(key, def)		MCFG_Float(s_pszCfg, key, def)

enum tmp_e
{
	TMP_IDLE1,		// 0
	TMP_RELOAD,	// 1
	TMP_DRAW,		// 2
	TMP_SHOOT1,	// 3
	TMP_SHOOT2,	// 4
	TMP_SHOOT3	// 5
};

static bool TMP_HasCfg()
{
	static int iState = -1;

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float TMP_Time(const char *pszKey, float flDef)
{
	float flValue = CFG_Float(pszKey, flDef);

	if (flValue <= 0.0f)
		flValue = flDef;
	return flValue;
}

static void TMP_GetKick(const char *pszKey, float *pOut, const float *pDefaults)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : pDefaults[i];
}

LINK_ENTITY_TO_CLASS(weapon_tmp, CTMP)

float CTMP::GetMaxSpeed(void)
{
	// 持枪移速：读 txt 的 WalkSpeed，没写就沿用原版该枪的移速
	const float flSpeed = CFG_Float("WalkSpeed", TMP_MAX_SPEED);

	return flSpeed > 0.0f ? flSpeed : TMP_MAX_SPEED;
}

void CTMP::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_tmp");

	Precache();
	m_iId = WEAPON_TMP;
	SET_MODEL(ENT(pev), (char *)MCFG_Path(CFG_Str("WModel", "models/w_tmp.mdl")));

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

void CTMP::Precache(void)
{
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("VModel", "models/v_tmp.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("PModel", "models/p_tmp.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("WModel", "models/w_tmp.mdl")));

	PRECACHE_SOUND((char *)MCFG_Path(CFG_Str("FireSound", "weapons/tmp-1.wav")));

	m_iShell = PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("ShellModel", "models/rshell.mdl")));
	m_usFireTMP = PRECACHE_EVENT(1, (char *)CFG_Str("EventFile", "events/tmp.sc"));
}

int CTMP::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "9mm";
	p->iMaxAmmo1 = CFG_Int("MaxAmmo", 9999);	// 备弹上限由 txt 的 MaxAmmo 决定，默认基本无限制
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = CFG_Int("Clip", TMP_MAX_CLIP);
	p->iSlot = 0;
	p->iPosition = 11;
	p->iId = m_iId = WEAPON_TMP;
	p->iFlags = 0;
	p->iWeight = CFG_Int("Weight", TMP_WEIGHT);

	return 1;
}

BOOL CTMP::Deploy(void)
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
	if (!TMP_HasCfg())
		return FALSE;

	m_flNextCfgInspect = gpGlobals->time + duration_t(TMP_Time("InspectReadyTime", 0.75f));

	const float flDrawTime = TMP_Time("DrawAnimTime", 0.75f);

	m_bAttackHeld = false;
	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	BOOL bDeployed = DefaultDeploy((char *)MCFG_Path(CFG_Str("VModel", "models/v_tmp.mdl")),
	                               (char *)MCFG_Path(CFG_Str("PModel", "models/p_tmp.mdl")),
	                               CFG_Int("DrawAnim", TMP_DRAW), "onehanded", UseDecrement() != FALSE);

	if (bDeployed)
	{
		// 抬枪期间能不能开火/换枪，由 txt 的 DrawAnimTime 决定（DefaultDeploy 里原本写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CTMP::SecondaryAttack(void)
{
}

void CTMP::PrimaryAttack(void)
{
	if (!TMP_HasCfg())
		return;

	const float flAccuracy = m_flAccuracy;

	const float flSpreadGround = CFG_Float("BulletSpread", 0.03f) * flAccuracy;
	const float flSpreadWalking = CFG_Float("BulletSpreadWalking", CFG_Float("BulletSpread", 0.03f)) * flAccuracy;
	const float flSpreadAir = CFG_Float("BulletSpreadAir", 0.25f) * flAccuracy;

	const duration_t flCycleTime = duration_t(TMP_Time("ShootCycle", 0.07f));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		TMPFire(flSpreadAir, flCycleTime, FALSE);
	else if (m_pPlayer->pev->velocity.Length2D() > 140)
		TMPFire(flSpreadWalking, flCycleTime, FALSE);
	else
		TMPFire(flSpreadGround, flCycleTime, FALSE);
}

void CTMP::TMPFire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	m_bDelayFire = true;
	m_iShotsFired++;

	const bool bSweepShot = m_bAttackHeld;
	if (bSweepShot)
		m_bStopFirePending = true;

	m_bAttackHeld = true;

	{
		const float flFactor = CFG_Float("AccuracyFactor", (float)200);
		const float flAdd = CFG_Float("AccuracyAdd", 0.55f);
		const float flMax = CFG_Float("AccuracyMax", 1.4f);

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
			const float flStopTime = TMP_Time("StopAnimTime", 0.35f);

			SendWeaponAnim(CFG_Int("StopAnim", 11), UseDecrement() != FALSE);

			m_bStopFirePending = false;
			m_bAttackHeld = false;
			m_bStopAnimDone = true;
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			return;
		}

		if (!m_fInReload && m_pPlayer->ammo_9mm > 0)
		{
			const duration_t flReloadTime = duration_t(TMP_Time("ReloadTime", 2.12f));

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
	float flDamage = CFG_Int("Damage", 20);
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = CFG_Int("DamageZB", 20);
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = CFG_Int("DamageZB", 20);
#endif

	vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread, 8192,
		CFG_Int("Penetration", 1), BULLET_PLAYER_9MM,
		flDamage, CFG_Float("RangeModifier", 0.85f),
		m_pPlayer->pev, FALSE, m_pPlayer->random_seed);

	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireTMP, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), bSweepShot ? 1 : 0, FALSE);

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

	const float flFireAnim = TMP_Time("FireAnimTime", 0.7f);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;
	m_flNextCfgInspect = gpGlobals->time;
	pev->iuser2 = 1;

	{
		float flKick[7];

		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			const float flDef[7] = { 1.1, 0.5, 0.35, 0.045, 4.5, 3.5, 6 };
			TMP_GetKick("KickBackWalking", flKick, flDef);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			const float flDef[7] = { 0.8, 0.4, 0.2, 0.03, 3.0, 2.5, 7 };
			TMP_GetKick("KickBackNotOnGround", flKick, flDef);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			const float flDef[7] = { 0.7, 0.35, 0.125, 0.025, 2.5, 2.0, 10 };
			TMP_GetKick("KickBackDucking", flKick, flDef);
		}
		else
		{
			const float flDef[7] = { 0.725, 0.375, 0.15, 0.025, 2.75, 2.25, 9 };
			TMP_GetKick("KickBackDefault", flKick, flDef);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}
}

void CTMP::Reload(void)
{
	if (!TMP_HasCfg())
		return;

	if (m_pPlayer->ammo_9mm <= 0)
		return;

	const duration_t flReloadTime = duration_t(TMP_Time("ReloadTime", 2.12f));
	const int iClip = CFG_Int("Clip", TMP_MAX_CLIP);

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	if (DefaultReload(iClip, CFG_Int("ReloadAnim", TMP_RELOAD), flReloadTime))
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

void CTMP::WeaponIdle(void)
{
	if (!(m_pPlayer->pev->button & IN_ATTACK))
	{
		m_bAttackHeld = false;
		m_bStopAnimDone = false;
	}

	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	if (m_iClip <= 0 && m_pPlayer->ammo_9mm <= 0)
		m_bStopFirePending = false;

	if (m_bStopFirePending && !m_bStopAnimDone
			&& !(m_pPlayer->pev->button & IN_ATTACK))
	{
		const float flStopTime = TMP_Time("StopAnimTime", 0.35f);

		SendWeaponAnim(CFG_Int("StopAnim", 11), UseDecrement() != FALSE);

		m_bStopFirePending = false;
		m_bStopAnimDone = true;
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
		return;
	}

	if (HandleWeaponRunIdle(this, s_pszCfg, CFG_Int("IdleAnim", TMP_IDLE1),
			m_flNextRunIdle, CFG_Int("RunIdleAnim", 0),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(TMP_Time("IdleTime", 20.0f));
	SendWeaponAnim(CFG_Int("IdleAnim", TMP_IDLE1), UseDecrement() != FALSE);
}

void CTMP::Inspect()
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
