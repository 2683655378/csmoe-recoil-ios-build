/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").
*
****/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "moe_cfg.h"
#include "wpn_run.h"
#include "wpn_galil.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ============================================================================
// Galil 配置表：scripts/weapon_galil.txt（moe_cfg 解析，Key: Value）
// 整套逻辑照抄 M4A1（wpn_m4a1.cpp），键名完全一致，只是数值换成 Galil 的。
// 没有 scripts/weapon_galil.txt 时这把枪整个不可用（不能掏出、不能开火）。
// ============================================================================
static const char *s_pszCfg = "weapon_galil";

#define GCFG_Str(key, def)		MCFG_Str(s_pszCfg, key, def)
#define GCFG_Int(key, def)		MCFG_Int(s_pszCfg, key, def)
#define GCFG_Float(key, def)	MCFG_Float(s_pszCfg, key, def)

// 动作序号（和 M4A1 同一套排布：0 待机 / 1 换弹 / 2 掏枪 / 3~5 开火）
// 序号可在 txt 里用 DrawAnim / ReloadAnim / IdleAnim 覆盖
enum galil_e
{
	GALIL_IDLE1,	// 0
	GALIL_RELOAD,	// 1
	GALIL_DRAW,		// 2
	GALIL_SHOOT1,	// 3
	GALIL_SHOOT2,	// 4
	GALIL_SHOOT3	// 5
};

// 强制适配：没有 scripts/weapon_galil.txt 时这把枪整个不可用
static bool GALIL_HasCfg()
{
	static int iState = -1;		// -1 未知 / 0 没有 / 1 有

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float GALIL_Time(const char *pszKey, float flDef)
{
	float flValue = GCFG_Float(pszKey, flDef);

	if (flValue <= 0.0f)
		flValue = flDef;
	return flValue;
}

// 后坐走公用 CBasePlayerWeapon::KickBack()。txt 里写了完整 7 个数就覆盖，
// 没写（或不足 7 个）就回落到公用的原版 CS 后坐值（各姿态一组）
static void GALIL_GetKick(const char *pszKey, float *pOut, const float *pDefaults)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : pDefaults[i];
}

LINK_ENTITY_TO_CLASS(weapon_galil, CGalil)

float CGalil::GetMaxSpeed(void)
{
	// 持枪移速：读 txt 的 WalkSpeed，没写就沿用原版该枪的移速
	const float flSpeed = GCFG_Float("WalkSpeed", GALIL_MAX_SPEED);

	return flSpeed > 0.0f ? flSpeed : GALIL_MAX_SPEED;
}

void CGalil::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_galil");

	Precache();
	m_iId = WEAPON_GALIL;
	SET_MODEL(ENT(pev), (char *)GCFG_Str("WModel", "models/w_galil.mdl"));

	m_iDefaultAmmo = GCFG_Int("Amount", GCFG_Int("MaxAmmo", 9999));	// 出生弹药总量：Amount 优先，没写就用 MaxAmmo
	m_flAccuracy = GCFG_Float("AccuracyBase", 0.2f);
	m_iShotsFired = 0;
	m_bDelayFire = true;

	// run 状态复位：iuser2 = 1 表示静止待机
	pev->iuser2 = 1;
	m_flNextRunIdle = gpGlobals->time;
	m_flNextFireLock = gpGlobals->time;
	m_bAttackHeld = false;
	m_bStopFirePending = false;
	m_bStopAnimDone = false;

	FallInit();
}

void CGalil::Precache(void)
{
	PRECACHE_MODEL((char *)GCFG_Str("VModel", "models/v_galil.mdl"));
	PRECACHE_MODEL((char *)GCFG_Str("PModel", "models/p_galil.mdl"));
	PRECACHE_MODEL((char *)GCFG_Str("WModel", "models/w_galil.mdl"));

	// 只有一条开火枪声（开火事件在客户端，靠它播）
	PRECACHE_SOUND((char *)MCFG_Path(GCFG_Str("FireSound", "weapons/galil-1.wav")));

	m_iShell = PRECACHE_MODEL((char *)GCFG_Str("ShellModel", "models/rshell.mdl"));
	m_usFireGalil = PRECACHE_EVENT(1, (char *)GCFG_Str("EventFile", "events/galil.sc"));
}

int CGalil::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = "556Nato";
	p->iMaxAmmo1 = GCFG_Int("MaxAmmo", 9999);	// 备弹上限由 txt 的 MaxAmmo 决定，默认基本无限制
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = GCFG_Int("Clip", GALIL_MAX_CLIP);
	p->iSlot = 0;
	p->iPosition = 17;
	p->iId = m_iId = WEAPON_GALIL;
	p->iFlags = 0;
	p->iWeight = GCFG_Int("Weight", GALIL_WEIGHT);

	return 1;
}

BOOL CGalil::Deploy(void)
{
#ifndef CLIENT_DLL
	if (m_pPlayer->IsAlive())
		CheckWeapon(m_pPlayer, this);
#endif
	m_bDelayFire = true;
	iShellOn = 1;
	m_bStopFirePending = false;	// 换枪时不补收枪动作
	m_bStopAnimDone = false;
	m_flAccuracy = GCFG_Float("AccuracyBase", 0.2f);
	m_iShotsFired = 0;
	if (!GALIL_HasCfg())
		return FALSE;	// 缺 weapon_galil.txt：不许掏出来

	m_flNextCfgInspect = gpGlobals->time + duration_t(GALIL_Time("InspectReadyTime", 0.75f));

	const float flDrawTime = GALIL_Time("DrawAnimTime", 0.75f);

	m_bAttackHeld = false;
	// 掏出动作期间先不让 run 抢帧
	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	BOOL bDeployed = DefaultDeploy((char *)GCFG_Str("VModel", "models/v_galil.mdl"),
	                               (char *)GCFG_Str("PModel", "models/p_galil.mdl"),
	                               GCFG_Int("DrawAnim", GALIL_DRAW), "ak47", UseDecrement() != FALSE);

	if (bDeployed)
	{
		// 抬枪期间能不能开火/换枪，由 txt 的 DrawAnimTime 决定（DefaultDeploy 里原本写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CGalil::SecondaryAttack(void)
{
	// 没有开镜/三连发，右键不占动作
}

void CGalil::PrimaryAttack(void)
{
	if (!GALIL_HasCfg())
		return;	// 缺配置：不能开火

	const float flAccuracy = m_flAccuracy;

	const float flSpreadGround = GCFG_Float("BulletSpread", 0.0375f) * flAccuracy;
	const float flSpreadWalking = GCFG_Float("SpreadWalking", 0.04f)
		+ GCFG_Float("AccuracyWalking", 0.07f) * flAccuracy;
	const float flSpreadAir = GCFG_Float("SpreadNotOnGround", 0.04f)
		+ GCFG_Float("AccuracyNotOnGround", 0.3f) * flAccuracy;

	const duration_t flCycleTime = duration_t(GALIL_Time("ShootCycle", 0.0875f));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		GalilFire(flSpreadAir, flCycleTime, FALSE);
	else if (m_pPlayer->pev->velocity.Length2D() > 140)
		GalilFire(flSpreadWalking, flCycleTime, FALSE);
	else
		GalilFire(flSpreadGround, flCycleTime, FALSE);
}

void CGalil::GalilFire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	m_bDelayFire = true;
	m_iShotsFired++;

	// 只有「上一枪之后扳机一直没松」才进入扫射（8/9/10）。
	// 按住后的第一发一定是单点动作 3/4/5，从第二发起才切到扫射。
	const bool bSweepShot = m_bAttackHeld;
	if (bSweepShot)
		m_bStopFirePending = true;	// 扫射过的这一轮，结束时要补 11 号收枪帧

	m_bAttackHeld = true;

	// 精度累积：shots^3 / AccuracyFactor + AccuracyAdd，上限 AccuracyMax
	{
		const float flFactor = GCFG_Float("AccuracyFactor", 200.0f);
		const float flAdd = GCFG_Float("AccuracyAdd", 0.35f);
		const float flMax = GCFG_Float("AccuracyMax", 1.25f);

		m_flAccuracy = (flFactor > 0.0f)
			? ((float)(m_iShotsFired * m_iShotsFired * m_iShotsFired) / flFactor) + flAdd
			: flAdd;

		if (m_flAccuracy > flMax)
			m_flAccuracy = flMax;
	}

	if (m_iClip <= 0)
	{
		// 一梭子把弹匣打空：这一轮连发结束，最后一发先补 11 号收枪动作。
		if (m_bStopFirePending && !m_bStopAnimDone)
		{
			const float flStopTime = GALIL_Time("StopAnimTime", 0.35f);

			SendWeaponAnim(GCFG_Int("StopAnim", 11), UseDecrement() != FALSE);

			m_bStopFirePending = false;
			m_bAttackHeld = false;
			m_bStopAnimDone = true;		// 这一次按住期间只补一次
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			return;
		}

		// 空仓但身上还有备弹：按着开火键不松也要自动换弹
		if (!m_fInReload && m_pPlayer->ammo_556nato > 0)
		{
			const duration_t flReloadTime = duration_t(GALIL_Time("ReloadTime", 2.45f));

			// 先把攻击计时顶到换弹结束，避免按住不放时每帧重复触发 Reload()
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
			Reload();
			return;
		}

		// 弹匣、备弹全空：只出空枪音效，不换弹、不发任何动作（尤其不播 11）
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
	float flDamage = GCFG_Int("Damage", GALIL_DAMAGE);
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = GCFG_Int("DamageZB", GALIL_DAMAGE);
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = GCFG_Int("DamageZB", GALIL_DAMAGE);
#endif

	vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread, 8192,
		GCFG_Int("Penetration", 2), BULLET_PLAYER_556MM,
		flDamage, GCFG_Float("RangeModifier", GALIL_RANGE_MODIFER),
		m_pPlayer->pev, FALSE, m_pPlayer->random_seed);

	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	// bparam1 = 是否连发：客户端事件据此在 3/4/5（单点）和 8/9/10（连发）之间挑帧
	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireGalil, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), bSweepShot ? 1 : 0, FALSE);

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

	// 开火动作整段时长：这段时间里跑动/待机都不能插进来
	const float flFireAnim = GALIL_Time("FireAnimTime", 0.9f);
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;	// 同一段硬锁：开火动作播完才允许蹲/跳切动作
	m_flNextCfgInspect = gpGlobals->time;
	pev->iuser2 = 1;	// 开火打断跑动帧，之后重新判定

	{
		float flKick[7];

		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			const float flDef[7] = { 1.0f, 0.45f, 0.28f, 0.045f, 3.75f, 3.0f, 7.0f };
			GALIL_GetKick("KickBackWalking", flKick, flDef);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			const float flDef[7] = { 1.2f, 0.5f, 0.23f, 0.15f, 5.5f, 3.5f, 6.0f };
			GALIL_GetKick("KickBackNotOnGround", flKick, flDef);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			const float flDef[7] = { 0.6f, 0.3f, 0.2f, 0.0125f, 3.25f, 2.0f, 7.0f };
			GALIL_GetKick("KickBackDucking", flKick, flDef);
		}
		else
		{
			const float flDef[7] = { 0.65f, 0.35f, 0.25f, 0.015f, 3.5f, 2.25f, 7.0f };
			GALIL_GetKick("KickBackDefault", flKick, flDef);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}
}

void CGalil::Reload(void)
{
	if (!GALIL_HasCfg())
		return;	// 缺配置：不能换弹

	if (m_pPlayer->ammo_556nato <= 0)
		return;

	const duration_t flReloadTime = duration_t(GALIL_Time("ReloadTime", 2.45f));
	const int iClip = GCFG_Int("Clip", GALIL_MAX_CLIP);

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	if (DefaultReload(iClip, GCFG_Int("ReloadAnim", GALIL_RELOAD), flReloadTime))
	{
#ifndef CLIENT_DLL
		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = 1.43s;
			m_flTimeWeaponIdle = flReloadTime + 0.5s;
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
		m_pPlayer->SetAnimation(PLAYER_RELOAD);
#endif
		m_flAccuracy = GCFG_Float("AccuracyBase", 0.2f);
		m_iShotsFired = 0;
		m_bDelayFire = false;
		m_bStopFirePending = false;	// 换弹时不再补收枪帧

		// 换弹动作期间也不许 run 抢帧（DefaultReload 自己把 idle 计时写成 换弹时长+0.5）
		m_flNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;
	}
}

void CGalil::WeaponIdle(void)
{
	// 能走到这里说明这一帧没在开火（扳机已松），连发状态结束
	if (!(m_pPlayer->pev->button & IN_ATTACK))
	{
		m_bAttackHeld = false;
		m_bStopAnimDone = false;	// 松手了，下一次按住可以重新补收枪
	}

	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 没弹药（弹匣、备弹都空）时不补 11：空响点一下不该出收枪帧
	if (m_iClip <= 0 && m_pPlayer->ammo_556nato <= 0)
		m_bStopFirePending = false;

	// 持续开火结束（扳机一松）从 8/9/10 切到 11 号收枪动作，同一次按住只补一次
	if (m_bStopFirePending && !m_bStopAnimDone
			&& !(m_pPlayer->pev->button & IN_ATTACK))
	{
		const float flStopTime = GALIL_Time("StopAnimTime", 0.35f);

		SendWeaponAnim(GCFG_Int("StopAnim", 11), UseDecrement() != FALSE);

		m_bStopFirePending = false;
		m_bStopAnimDone = true;
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);	// 收枪动作期间不许 run 抢帧
		return;
	}

	// 跑动动作必须先于 m_flTimeWeaponIdle 的早退判断
	if (HandleWeaponRunIdle(this, s_pszCfg, GCFG_Int("IdleAnim", GALIL_IDLE1),
			m_flNextRunIdle, GCFG_Int("RunIdleAnim", 0),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(GALIL_Time("IdleTime", 20.0f));
	SendWeaponAnim(GCFG_Int("IdleAnim", GALIL_IDLE1), UseDecrement() != FALSE);
}

void CGalil::Inspect()
{
#ifndef CLIENT_DLL
	if (m_fInReload)
		return;

	// 公用检视：动作帧、时长、随机、开关全部读 weapon_galil.txt
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	// 真播了检视才补 run 锁：检视期间不许跑动/待机抢帧
	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}

}
