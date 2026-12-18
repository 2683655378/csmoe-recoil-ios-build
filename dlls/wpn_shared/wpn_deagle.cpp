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
#include "wpn_deagle.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ============================================================================
// Desert Eagle 配置表：scripts/weapon_deagle.txt（键名与 M4A1 / MP5 一致）
// 没有这个 txt 时这把枪整个不可用（不能掏出、不能开火、不能换弹）
// ============================================================================
static const char *s_pszCfg = "weapon_deagle";

#define DCFG_Str(key)			MCFG_Str(s_pszCfg, key, "")
#define DCFG_Int(key)			MCFG_Int(s_pszCfg, key, 0)
#define DCFG_Float(key)			MCFG_Float(s_pszCfg, key, 0.0f)

enum deagle_e
{
	DEAGLE_IDLE1,		// 0
	DEAGLE_SHOOT1,		// 1
	DEAGLE_SHOOT2,		// 2
	DEAGLE_SHOOT_EMPTY,	// 3
	DEAGLE_RELOAD,		// 4
	DEAGLE_DRAW		// 5
};

static bool DEAGLE_HasCfg()
{
	static int iState = -1;

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float DEAGLE_Time(const char *pszKey)
{
	return DCFG_Float(pszKey);	// txt 没写就是 0
}

static void DEAGLE_GetKick(const char *pszKey, float *pOut)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : 0.0f;	// 不写满 7 个就没后坐
}

LINK_ENTITY_TO_CLASS(weapon_deagle, CDEAGLE)

float CDEAGLE::GetMaxSpeed(void)
{
	// 持枪移速：只认 txt 的 WalkSpeed
	const float flSpeed = DCFG_Float("WalkSpeed");

	return flSpeed;	// 没写就是 0
}

void CDEAGLE::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_deagle");

	Precache();
	m_iId = WEAPON_DEAGLE;
	SET_MODEL(ENT(pev), (char *)MCFG_Path(DCFG_Str("WModel")));

	m_iDefaultAmmo = DCFG_Int("Amount");	// 出生弹药总量：Amount 优先
	m_flAccuracy = DCFG_Float("AccuracyBase");
	m_iShotsFired = 0;
	m_bDelayFire = true;
	m_flLastFire = invalid_time_point;

	pev->iuser2 = 1;
	m_flNextRunIdle = gpGlobals->time;
	m_flNextFireLock = gpGlobals->time;

	FallInit();
}

void CDEAGLE::Precache(void)
{
	PRECACHE_MODEL((char *)MCFG_Path(DCFG_Str("VModel")));
	PRECACHE_MODEL((char *)MCFG_Path(DCFG_Str("PModel")));
	PRECACHE_MODEL((char *)MCFG_Path(DCFG_Str("WModel")));
#ifdef ENABLE_SHIELD
	PRECACHE_MODEL((char *)MCFG_Path(DCFG_Str("ShieldVModel")));
#endif

	PRECACHE_SOUND((char *)MCFG_Path(DCFG_Str("FireSound")));

	m_iShell = PRECACHE_MODEL((char *)MCFG_Path(DCFG_Str("ShellModel")));
	m_usFireDeagle = PRECACHE_EVENT(1, (char *)DCFG_Str("EventFile"));
}

int CDEAGLE::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = (char *)DCFG_Str("AmmoType");
	p->iMaxAmmo1 = DCFG_Int("MaxAmmo");	// 备弹上限由 txt 决定，默认基本无限制
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = DCFG_Int("Clip");
	p->iSlot = DCFG_Int("Slot");
	p->iPosition = DCFG_Int("Position");
	p->iId = m_iId = WEAPON_DEAGLE;
	p->iFlags = 0;
	p->iWeight = DCFG_Int("Weight");

	return 1;
}

BOOL CDEAGLE::Deploy(void)
{
	if (!DEAGLE_HasCfg())
		return FALSE;

	m_flAccuracy = DCFG_Float("AccuracyBase");
	m_iShotsFired = 0;
	m_bDelayFire = true;
	m_iWeaponState &= ~WPNSTATE_SHIELD_DRAWN;
	m_pPlayer->m_bShieldDrawn = false;

	m_flNextCfgInspect = gpGlobals->time + duration_t(DEAGLE_Time("InspectReadyTime"));

	const float flDrawTime = DEAGLE_Time("DrawAnimTime");

	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	BOOL bDeployed;
#ifdef ENABLE_SHIELD
	if (m_pPlayer->HasShield() != false)
		bDeployed = DefaultDeploy((char *)MCFG_Path(DCFG_Str("ShieldVModel")),
			(char *)MCFG_Path(DCFG_Str("PModel")),
			DCFG_Int("DrawAnim"), "shieldgun", UseDecrement() != FALSE);
	else
#endif
	{
		bDeployed = DefaultDeploy((char *)MCFG_Path(DCFG_Str("VModel")),
			(char *)MCFG_Path(DCFG_Str("PModel")),
			DCFG_Int("DrawAnim"), "onehanded", UseDecrement() != FALSE);
	}

	if (bDeployed)
	{
		// 抬枪多久能开火由 txt 的 DrawAnimTime 决定（DefaultDeploy 里写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CDEAGLE::PrimaryAttack(void)
{
	if (!DEAGLE_HasCfg())
		return;

	// 三档散布：都在 txt 里，按「散布系数 *（1 - 当前精度）」算，跟原版公式一致
	const float flAccuracy = m_flAccuracy;
	const float flFactor = 1.0f - flAccuracy;

	const float flSpreadAir = DCFG_Float("SpreadAir") * flFactor;
	const float flSpreadRun = DCFG_Float("SpreadRun") * flFactor;
	const float flSpreadDuck = DCFG_Float("SpreadDuck") * flFactor;
	const float flSpreadStand = DCFG_Float("SpreadStand") * flFactor;

	const duration_t flCycleTime = duration_t(DEAGLE_Time("ShootCycle"));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		DEAGLEFire(flSpreadAir, flCycleTime, FALSE);
	else if (m_pPlayer->pev->velocity.Length2D() > DCFG_Float("RunSpeedThreshold"))
		DEAGLEFire(flSpreadRun, flCycleTime, FALSE);
	else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		DEAGLEFire(flSpreadDuck, flCycleTime, FALSE);
	else
		DEAGLEFire(flSpreadStand, flCycleTime, FALSE);
}

void CDEAGLE::SecondaryAttack(void)
{
	ShieldSecondaryFire(SHIELDGUN_UP, SHIELDGUN_DOWN);
}

void CDEAGLE::DEAGLEFire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	// 半自动锁：松开扳机前不再补第二发（玩家按键松开时基类会把 m_iShotsFired 清零）
	m_iShotsFired++;

	if (m_iShotsFired > 1)
		return;

	// 连射精度衰减：离上一发越近越散，区间与速度都在 txt 里
	if (m_flLastFire != invalid_time_point)
	{
		const float flWindow = DCFG_Float("AccuracyWindow");
		const float flDecay = DCFG_Float("AccuracyDecay");

		m_flAccuracy -= (flWindow - ((gpGlobals->time - m_flLastFire) / 1s)) * flDecay;

		if (m_flAccuracy > DCFG_Float("AccuracyMax"))
			m_flAccuracy = DCFG_Float("AccuracyMax");
		else if (m_flAccuracy < DCFG_Float("AccuracyMin"))
			m_flAccuracy = DCFG_Float("AccuracyMin");
	}

	m_flLastFire = gpGlobals->time;
	m_flNextCfgInspect = gpGlobals->time;

	if (m_iClip <= 0)
	{
		// 按住开火时基类不走 IN_RELOAD 分支，空匣由武器自己发起换弹
		if (AutoReloadOnEmpty())
		{
			const duration_t flReloadTime = duration_t(DEAGLE_Time("ReloadTime"));

			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
			m_flNextRunIdle = gpGlobals->time + flReloadTime + duration_t(DCFG_Float("IdlePadAfterReload"));
			return;
		}

		if (m_fFireOnEmpty)
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(DCFG_Float("LastShotCooldown"));
		}

		return;
	}

	m_iClip--;
	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;
	SetPlayerShieldAnim();
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	m_pPlayer->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;

	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread,
		DCFG_Float("Range"), DCFG_Int("Penetration"), BULLET_PLAYER_50AE,
		GetDamage(), DCFG_Float("RangeModifier"),
		m_pPlayer->pev, TRUE, m_pPlayer->random_seed);

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireDeagle, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), m_iClip != 0, FALSE);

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

	const float flFireAnim = DEAGLE_Time("FireAnimTime");
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;
	pev->iuser2 = 1;

	ResetPlayerShieldAnim();

	{
		float flKick[7];
		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			DEAGLE_GetKick("KickBackWalking", flKick);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			DEAGLE_GetKick("KickBackNotOnGround", flKick);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			DEAGLE_GetKick("KickBackDucking", flKick);
		}
		else
		{
			DEAGLE_GetKick("KickBackDefault", flKick);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}

	m_pPlayer->pev->punchangle.x -= DCFG_Float("PunchKick");
}

void CDEAGLE::Reload(void)
{
	if (!DEAGLE_HasCfg())
		return;

	if (m_pPlayer->ammo_50ae <= 0)
		return;

	const duration_t flReloadTime = duration_t(DEAGLE_Time("ReloadTime"));
	const int iClip = DCFG_Int("Clip");

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	if (DefaultReload(iClip, DCFG_Int("ReloadAnim"), flReloadTime))
	{
#ifndef CLIENT_DLL
		m_pPlayer->SetAnimation(PLAYER_RELOAD);

		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = flReloadTime;
			m_flTimeWeaponIdle = flReloadTime + duration_t(DCFG_Float("IdlePadAfterReload"));
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
#endif
		m_flAccuracy = DCFG_Float("AccuracyBase");
		m_iShotsFired = 0;
		m_bDelayFire = false;

		m_flNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;
	}
}

void CDEAGLE::WeaponIdle(void)
{
	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 移动跑动帧：txt 的 RunEnabled / RunIdleAnim 驱动（不写 RunIdleAnim 时默认帧 0）
	if (HandleWeaponRunIdle(this, s_pszCfg, DCFG_Int("IdleAnim"),
			m_flNextRunIdle, DCFG_Int("RunIdleAnim"),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(DEAGLE_Time("IdleTime"));

	if (m_iWeaponState & WPNSTATE_SHIELD_DRAWN)
		SendWeaponAnim(SHIELDGUN_DRAWN_IDLE, UseDecrement() != FALSE);
	else
		SendWeaponAnim(DCFG_Int("IdleAnim"), UseDecrement() != FALSE);
}

float CDEAGLE::GetDamage() const
{
	float flDamage = DCFG_Float("Damage");
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = DCFG_Float("DamageZB");
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = DCFG_Float("DamageZB");
#endif
	return flDamage;
}

void CDEAGLE::Inspect()
{
#ifndef CLIENT_DLL
	if (!DEAGLE_HasCfg())
		return;

	if (m_fInReload)
		return;

	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}

}
