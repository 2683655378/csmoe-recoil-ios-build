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
#include "wpn_glock18.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

#ifdef CLIENT_DLL
extern bool g_bGlockBurstMode;
#endif

// ============================================================================
// Glock 18 配置表：scripts/weapon_glock18.txt（键名与 M4A1 / DEAGLE 一致）
// 没有这个 txt 时这把枪整个不可用（不能掏出、不能开火、不能换弹）
// ============================================================================
static const char *s_pszCfg = "weapon_glock18";

#define GLCFG_Str(key, def)		MCFG_Str(s_pszCfg, key, def)
#define GLCFG_Int(key, def)		MCFG_Int(s_pszCfg, key, def)
#define GLCFG_Float(key, def)	MCFG_Float(s_pszCfg, key, def)

static bool GLOCK18_HasCfg()
{
	static int iState = -1;

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float GLOCK18_Time(const char *pszKey, float flDef)
{
	float flValue = GLCFG_Float(pszKey, flDef);

	if (flValue <= 0.0f)
		flValue = flDef;
	return flValue;
}

static void GLOCK18_GetKick(const char *pszKey, float *pOut, const float *pDefaults)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : pDefaults[i];
}

enum glock18_e
{
	// 动作序列号与 deagle 完全一致：0 待机，1/2 开火，3 空枪，4 换弹，5 掏枪
	GLOCK18_IDLE1 = 0,
	GLOCK18_SHOOT1,
	GLOCK18_SHOOT2,
	GLOCK18_SHOOT_EMPTY,
	GLOCK18_RELOAD,
	GLOCK18_DRAW
};

enum glock18_shield_e
{
	GLOCK18_SHIELD_IDLE1,
	GLOCK18_SHIELD_SHOOT,
	GLOCK18_SHIELD_SHOOT2,
	GLOCK18_SHIELD_SHOOT_EMPTY,
	GLOCK18_SHIELD_RELOAD,
	GLOCK18_SHIELD_DRAW,
	GLOCK18_SHIELD_IDLE,
	GLOCK18_SHIELD_UP,
	GLOCK18_SHIELD_DOWN
};

LINK_ENTITY_TO_CLASS(weapon_glock18, CGLOCK18)

float CGLOCK18::GetMaxSpeed(void)
{
	// 持枪移速：读 txt 的 WalkSpeed，没写就沿用原版该枪的移速
	const float flSpeed = GLCFG_Float("WalkSpeed", GLOCK18_MAX_SPEED);

	return flSpeed > 0.0f ? flSpeed : GLOCK18_MAX_SPEED;
}

void CGLOCK18::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_glock18");

	Precache();
	m_iId = WEAPON_GLOCK18;
	SET_MODEL(ENT(pev), (char *)MCFG_Path(GLCFG_Str("WModel", "models/w_glock18.mdl")));

	m_bBurstFire = 0;
	m_iGlock18ShotsFired = 0;
	m_flGlock18Shoot = invalid_time_point;
	m_iDefaultAmmo = GLCFG_Int("Amount", GLOCK18_DEFAULT_GIVE);
	m_flAccuracy = GLCFG_Float("AccuracyBase", 0.9f);
	m_iWeaponState &= ~WPNSTATE_SHIELD_DRAWN;

	m_flNextRunIdle = gpGlobals->time;
	m_flNextFireLock = gpGlobals->time;
	pev->iuser2 = 1;	// run 状态复位：1 = 静止待机

	FallInit();
}

void CGLOCK18::Precache(void)
{
	PRECACHE_MODEL((char *)MCFG_Path(GLCFG_Str("VModel", "models/v_glock18.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(GLCFG_Str("PModel", "models/p_glock18.mdl")));
	PRECACHE_MODEL((char *)MCFG_Path(GLCFG_Str("WModel", "models/w_glock18.mdl")));
#ifdef ENABLE_SHIELD
	PRECACHE_MODEL("models/shield/v_shield_glock18.mdl");
#endif

	PRECACHE_SOUND((char *)MCFG_Path(GLCFG_Str("FireSound", "weapons/glock18-1.wav")));
	PRECACHE_SOUND("weapons/glock18-2.wav");
	PRECACHE_SOUND("weapons/clipout1.wav");
	PRECACHE_SOUND("weapons/clipin1.wav");
	PRECACHE_SOUND("weapons/sliderelease1.wav");
	PRECACHE_SOUND("weapons/slideback1.wav");
	PRECACHE_SOUND("weapons/357_cock1.wav");
	PRECACHE_SOUND("weapons/de_clipin.wav");
	PRECACHE_SOUND("weapons/de_clipout.wav");

	m_iShellId = m_iShell = PRECACHE_MODEL((char *)MCFG_Path(GLCFG_Str("ShellModel", "models/pshell.mdl")));
	m_usFireGlock18 = PRECACHE_EVENT(1, (char *)GLCFG_Str("EventFile", "events/glock18.sc"));
}

int CGLOCK18::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "9mm";
	p->iMaxAmmo1 = GLCFG_Int("MaxAmmo", MAX_AMMO_9MM);
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = GLCFG_Int("Clip", GLOCK18_MAX_CLIP);
	p->iSlot = 1;
	p->iPosition = 2;
	p->iId = m_iId = WEAPON_GLOCK18;
	p->iFlags = 0;
	p->iWeight = GLCFG_Int("Weight", GLOCK18_WEIGHT);

	return 1;
}

BOOL CGLOCK18::Deploy(void)
{
	if (!GLOCK18_HasCfg())
		return FALSE;

	m_bBurstFire = 0;
	m_iGlock18ShotsFired = 0;
	m_flGlock18Shoot = invalid_time_point;
	m_flAccuracy = GLCFG_Float("AccuracyBase", 0.9f);
	m_fMaxSpeed = GLOCK18_MAX_SPEED;
	m_iWeaponState &= ~WPNSTATE_SHIELD_DRAWN;
	m_pPlayer->m_bShieldDrawn = false;
	m_flNextCfgInspect = gpGlobals->time + duration_t(GLOCK18_Time("InspectReadyTime", 0.75f));

	const float flDrawTime = GLOCK18_Time("DrawAnimTime", 0.75f);

	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	const int iDrawAnim = GLCFG_Int("DrawAnim", GLOCK18_DRAW);

	BOOL bDeployed;
#ifdef ENABLE_SHIELD
	if (m_pPlayer->HasShield() != false)
		bDeployed = DefaultDeploy("models/shield/v_shield_glock18.mdl", "models/shield/p_shield_glock18.mdl",
			GLOCK18_SHIELD_DRAW, "shieldgun", UseDecrement() != FALSE);
	else
#endif
	{
		bDeployed = DefaultDeploy((char *)MCFG_Path(GLCFG_Str("VModel", "models/v_glock18.mdl")),
			(char *)MCFG_Path(GLCFG_Str("PModel", "models/p_glock18.mdl")),
			iDrawAnim, "onehanded", UseDecrement() != FALSE);
	}

	if (bDeployed)
	{
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CGLOCK18::SecondaryAttack(void)
{
	if (!GLOCK18_HasCfg())
		return;

	// 三连发切换由 txt 的 BurstEnabled 决定
	if (GLCFG_Int("BurstEnabled", 1) <= 0)
		return;

	if (m_iWeaponState & WPNSTATE_GLOCK18_BURST_MODE)
	{
		ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#Switch_To_SemiAuto");
		m_iWeaponState &= ~WPNSTATE_GLOCK18_BURST_MODE;
#ifdef CLIENT_DLL
		g_bGlockBurstMode = false;
#endif
	}
	else
	{
		ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#Switch_To_BurstFire");
		m_iWeaponState |= WPNSTATE_GLOCK18_BURST_MODE;
#ifdef CLIENT_DLL
		g_bGlockBurstMode = true;
#endif
	}

	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.3s;
}

void CGLOCK18::PrimaryAttack(void)
{
	if (!GLOCK18_HasCfg())
		return;

	const float flFactor = 1.0f - m_flAccuracy;
	const float flRunSpeed = GLCFG_Float("RunSpeedThreshold", 0.0f);

	if (m_iWeaponState & WPNSTATE_GLOCK18_BURST_MODE)
	{
		const duration_t flCycleTime = duration_t(GLOCK18_Time("BurstCycle", 0.5f));

		if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
			GLOCK18Fire(GLCFG_Float("BurstSpreadAir", 1.2f) * flFactor, flCycleTime, TRUE);
		else if (m_pPlayer->pev->velocity.Length2D() > flRunSpeed)
			GLOCK18Fire(GLCFG_Float("BurstSpreadRun", 0.185f) * flFactor, flCycleTime, TRUE);
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
			GLOCK18Fire(GLCFG_Float("BurstSpreadDuck", 0.095f) * flFactor, flCycleTime, TRUE);
		else
			GLOCK18Fire(GLCFG_Float("BurstSpreadStand", 0.3f) * flFactor, flCycleTime, TRUE);
	}
	else
	{
		const duration_t flCycleTime = duration_t(GLOCK18_Time("ShootCycle", 0.15f));

		if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
			GLOCK18Fire(GLCFG_Float("SpreadAir", 1.0f) * flFactor, flCycleTime, FALSE);
		else if (m_pPlayer->pev->velocity.Length2D() > flRunSpeed)
			GLOCK18Fire(GLCFG_Float("SpreadRun", 0.165f) * flFactor, flCycleTime, FALSE);
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
			GLOCK18Fire(GLCFG_Float("SpreadDuck", 0.075f) * flFactor, flCycleTime, FALSE);
		else
			GLOCK18Fire(GLCFG_Float("SpreadStand", 0.1f) * flFactor, flCycleTime, FALSE);
	}
}

void CGLOCK18::GLOCK18Fire(float flSpread, duration_t flCycleTime, BOOL fUseBurstMode)
{
	if (fUseBurstMode != FALSE)
	{
		m_iGlock18ShotsFired = 0;
	}
	else
	{
		m_iShotsFired++;

		if (m_iShotsFired > 1)
			return;
	}

	// 连射精度衰减：区间与速度都在 txt 里
	if (m_flLastFire != invalid_time_point)
	{
		const float flWindow = GLCFG_Float("AccuracyWindow", 0.325f);
		const float flDecay = GLCFG_Float("AccuracyDecay", 0.275f);
		const float flMax = GLCFG_Float("AccuracyMax", 0.9f);
		const float flMin = GLCFG_Float("AccuracyMin", 0.6f);

		m_flAccuracy -= (flWindow - ((gpGlobals->time - m_flLastFire) / 1s)) * flDecay;

		if (m_flAccuracy > flMax)
			m_flAccuracy = flMax;
		else if (m_flAccuracy < flMin)
			m_flAccuracy = flMin;
	}

	m_flLastFire = gpGlobals->time;
	m_flNextCfgInspect = gpGlobals->time;

	if (m_iClip <= 0)
	{
		if (m_fFireOnEmpty)
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + flCycleTime;
		}

		return;
	}

	m_iClip--;
	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;

#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;

	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread,
		GLCFG_Float("Range", 8192.0f), GLCFG_Int("Penetration", 1), BULLET_PLAYER_9MM,
		GetDamage(), GLCFG_Float("RangeModifier", GLOCK18_RANGE_MODIFER),
		m_pPlayer->pev, TRUE, m_pPlayer->random_seed);

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireGlock18, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), m_iClip != 0, FALSE);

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

	// 开火动作整段时长：这段时间里跑动/待机都不能插进来，否则开火帧会被跑动帧直接顶掉。
	// 和其它 txt 枪一样，run 锁也跟 FireAnimTime 走，所以这个值必须等于开火动作的真实时长，
	// 写大了（原来的 2.5s）就会出现「动作早播完了人还接不上 run」。
	const float flFireAnim = GLOCK18_Time("FireAnimTime", 0.6f);

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;
	// 开火动作是客户端事件直接改视图模型序列发的，服务端 pev->weaponanim 不会变，
	// 不把 iuser2 打回 1 就会一直以为「跑动帧还在播」，动作结束后永远不补发 run
	pev->iuser2 = 1;

	if (fUseBurstMode != FALSE)
	{
		m_iGlock18ShotsFired++;
		m_flGlock18Shoot = gpGlobals->time + duration_t(GLOCK18_Time("BurstInterval", 0.1f));
	}

	// 后坐力：四档 KickBack 与视角上抬量全部在 txt 里（默认值=原版 CS 手枪手感）
	{
		float flKick[7];

		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			const float flDef[7] = { 0.5, 0.3, 0.2, 0.02, 3.0, 2.0, 6 };
			GLOCK18_GetKick("KickBackWalking", flKick, flDef);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			const float flDef[7] = { 0.3, 0.2, 0.15, 0.015, 2.0, 1.5, 10 };
			GLOCK18_GetKick("KickBackNotOnGround", flKick, flDef);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			const float flDef[7] = { 0.2, 0.15, 0.12, 0.01, 2.0, 1.5, 10 };
			GLOCK18_GetKick("KickBackDucking", flKick, flDef);
		}
		else
		{
			const float flDef[7] = { 0.3, 0.2, 0.15, 0.015, 2.5, 1.5, 10 };
			GLOCK18_GetKick("KickBackDefault", flKick, flDef);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}

	m_pPlayer->pev->punchangle.x -= GLCFG_Float("PunchKick", 1.0f);
}

float CGLOCK18::GetDamage() const
{
	float flDamage = GLCFG_Float("Damage", GLOCK18_DAMAGE);
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = GLCFG_Float("DamageZB", GLOCK18_DAMAGE);
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = GLCFG_Float("DamageZB", GLOCK18_DAMAGE);
#endif
	return flDamage;
}

void CGLOCK18::Reload(void)
{
	if (!GLOCK18_HasCfg())
		return;

	if (m_pPlayer->ammo_9mm <= 0)
		return;

	int iAnim = GLCFG_Int("ReloadAnim", GLOCK18_RELOAD);

	if (m_pPlayer->HasShield() != false)
		iAnim = GLOCK18_SHIELD_RELOAD;

	const duration_t flReloadTime = duration_t(GLOCK18_Time("ReloadTime", 2.2f));

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;
	if (DefaultReload(GLCFG_Int("Clip", GLOCK18_MAX_CLIP), iAnim, flReloadTime))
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
		m_flAccuracy = GLCFG_Float("AccuracyBase", 0.9f);
		m_flNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;
	}
}

void CGLOCK18::WeaponIdle(void)
{
	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 移动跑动帧：txt 的 RunEnabled / RunIdleAnim 驱动
	if (HandleWeaponRunIdle(this, s_pszCfg, GLCFG_Int("IdleAnim", GLOCK18_IDLE1),
			m_flNextRunIdle, GLCFG_Int("RunIdleAnim", 0),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	if (m_pPlayer->HasShield() != false)
	{
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 20s;

		if (m_iWeaponState & WPNSTATE_SHIELD_DRAWN)
			SendWeaponAnim(GLOCK18_SHIELD_IDLE, UseDecrement() != FALSE);

		return;
	}

	if (!GLOCK18_HasCfg())
		return;

	if (m_iClip)
	{
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(GLOCK18_Time("IdleAnimTime", 3.0625f));
		SendWeaponAnim(GLCFG_Int("IdleAnim", GLOCK18_IDLE1), UseDecrement() != FALSE);
	}
	else
	{
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(GLOCK18_Time("IdleTime", 20.0f));
		SendWeaponAnim(GLCFG_Int("IdleAnim", GLOCK18_IDLE1), UseDecrement() != FALSE);
	}
}

void CGLOCK18::Inspect(void)
{
#ifndef CLIENT_DLL
	if (!GLOCK18_HasCfg())
		return;

	if (m_fInReload)
		return;

	// 检视走路子里的通用实现：读 txt 的 InspectEnabled / InspectAnim{...} / InspectTime{...} / InspectRandom
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}

}
