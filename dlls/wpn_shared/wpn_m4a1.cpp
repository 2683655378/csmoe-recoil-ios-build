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
#include "wpn_m4a1.h"
#include "wpn_recoil_engine.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ============================================================================
// M4A1 配置表：scripts/weapon_m4a1.txt（moe_cfg 解析，Key: Value）
// 模型 / 伤害 / 弹匣 / 散布 / 射速 / 后坐 / 音效 / 动作帧号 都在 txt 里改，
// 改完重进地图生效；txt 里没写的字段用下面给的默认值。
// ============================================================================
static const char *s_pszCfg = "weapon_m4a1";

#define M4CFG_Str(key)			MCFG_Str(s_pszCfg, key, "")
#define M4CFG_Int(key)			MCFG_Int(s_pszCfg, key, 0)
#define M4CFG_Float(key)		MCFG_Float(s_pszCfg, key, 0.0f)

// 动作序号和 AK47 同一套排布（0 待机 / 1 换弹 / 2 掏枪 / 3~5 连发三帧 / 6 检视）
// 序号仍可在 txt 里用 DrawAnim / ReloadAnim / IdleAnim / InspectAnim 覆盖
enum m4a1_e
{
	M4A1_IDLE1,		// 0
	M4A1_RELOAD,	// 1
	M4A1_DRAW,		// 2
	M4A1_SHOOT1,	// 3
	M4A1_SHOOT2,	// 4
	M4A1_SHOOT3,	// 5
	M4A1_INSPECT	// 6
};

// 强制适配：没有 scripts/weapon_m4a1.txt 时这把枪整个不可用
static bool M4_HasCfg()
{
	static int iState = -1;		// -1 未知 / 0 没有 / 1 有

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float M4_Time(const char *pszKey)
{
	return M4CFG_Float(pszKey);	// txt 没写就是 0
}

// 后坐参数：txt 里写满 7 个数才生效，不写满就是没后坐
static void M4_GetKick(const char *pszKey, float *pOut)
{
	float flVals[7];
	int iCount = MCFG_List(s_pszCfg, pszKey, "", flVals, 7);
	int i;

	for (i = 0; i < 7; i++)
		pOut[i] = (iCount >= 7) ? flVals[i] : 0.0f;
}

LINK_ENTITY_TO_CLASS(weapon_m4a1, CM4A1)

float CM4A1::GetMaxSpeed(void)
{
	// 持枪移速：只认 txt 的 WalkSpeed，没写就是 0
	return M4CFG_Float("WalkSpeed");
}

void CM4A1::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_m4a1");

	Precache();
	m_iId = WEAPON_M4A1;
	SET_MODEL(ENT(pev), (char *)M4CFG_Str("WModel"));

	m_iDefaultAmmo = M4CFG_Int("Amount");	// 出生弹药总量：Amount 优先，没写就用 MaxAmmo
	m_flAccuracy = M4CFG_Float("AccuracyBase");
	m_iShotsFired = 0;
	// CF 的 M4A1 没有消音器，不再读 mp_csgosilencedwpn
	m_bDelayFire = true;

	// run 状态复位：iuser2 = 1 表示静止待机
	pev->iuser2 = 1;
	m_flNextRunIdle = gpGlobals->time;
	m_flNextFireLock = gpGlobals->time;
	m_bAttackHeld = false;
	m_bStopFirePending = false;
	m_bStopAnimDone = false;
	recoil_engine::Attach(m_pPlayer, "weapon_m4a1", WEAPON_M4A1);

	FallInit();
}

void CM4A1::Precache(void)
{
	PRECACHE_MODEL((char *)M4CFG_Str("VModel"));
	PRECACHE_MODEL((char *)M4CFG_Str("PModel"));
	PRECACHE_MODEL((char *)M4CFG_Str("WModel"));

	// 只保留开火两条枪声（开火事件在客户端，靠它播）
	PRECACHE_SOUND((char *)MCFG_Path(M4CFG_Str("FireSound")));

	// 换弹（拔匣/插匣/拉栓）、掏出这几条音效不再由代码预载和播放，
	// 全部交给模型 QC 里的动作事件（event 5004 "weapons/xxx.wav"），客户端引擎自动按帧播放

	m_iShell = PRECACHE_MODEL((char *)M4CFG_Str("ShellModel"));
	m_usFireM4A1 = PRECACHE_EVENT(1, (char *)M4CFG_Str("EventFile"));
}

int CM4A1::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = (char *)M4CFG_Str("AmmoType");
	p->iMaxAmmo1 = M4CFG_Int("MaxAmmo");	// 备弹上限由 txt 的 MaxAmmo 决定，默认基本无限制
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = M4CFG_Int("Clip");
	p->iSlot = M4CFG_Int("Slot");
	p->iPosition = M4CFG_Int("Position");
	p->iId = m_iId = WEAPON_M4A1;
	p->iFlags = 0;
	p->iWeight = M4CFG_Int("Weight");

	return 1;
}

BOOL CM4A1::Deploy(void)
{
#ifndef CLIENT_DLL
	if (m_pPlayer->IsAlive())
		CheckWeapon(m_pPlayer, this);
#endif
	m_bDelayFire = true;
	iShellOn = 1;
	m_bStopFirePending = false;	// 换枪时不补收枪动作
	m_bStopAnimDone = false;
	m_flAccuracy = M4CFG_Float("AccuracyBase");
	m_iShotsFired = 0;
	recoil_engine::Attach(m_pPlayer, "weapon_m4a1", WEAPON_M4A1);
	if (!M4_HasCfg())
		return FALSE;	// 缺 weapon_m4a1.txt：不许掏出来

	m_flNextCfgInspect = gpGlobals->time + duration_t(M4_Time("InspectReadyTime"));

	const float flDrawTime = M4_Time("DrawAnimTime");

	m_bAttackHeld = false;
	// 掏出动作期间先不让 run 抢帧
	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	BOOL bDeployed = DefaultDeploy((char *)M4CFG_Str("VModel"),
	                               (char *)M4CFG_Str("PModel"),
	                               M4CFG_Int("DrawAnim"), "rifle", UseDecrement() != FALSE);

	if (bDeployed)
	{
		// 抬枪期间能不能开火/换枪，由 txt 的 DrawAnimTime 决定（DefaultDeploy 里原本写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CM4A1::SecondaryAttack(void)
{
	// 没有消音器了：右键不再装/拆消音，不播动作也不占时间
}

void CM4A1::PrimaryAttack(void)
{
	if (!M4_HasCfg())
		return;	// 缺配置：不能开火

	const float flAccuracy = m_flAccuracy;

	const float flSpreadGround = M4CFG_Float("BulletSpread") * flAccuracy;
	const float flSpreadWalking = M4CFG_Float("SpreadWalking")
		+ M4CFG_Float("AccuracyWalking") * flAccuracy;
	const float flSpreadAir = M4CFG_Float("SpreadNotOnGround")
		+ M4CFG_Float("AccuracyNotOnGround") * flAccuracy;

	const duration_t flCycleTime = duration_t(M4_Time("ShootCycle"));

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		M4A1Fire(flSpreadAir, flCycleTime, FALSE);
	else if (m_pPlayer->pev->velocity.Length2D() > 140)
		M4A1Fire(flSpreadWalking, flCycleTime, FALSE);
	else
		M4A1Fire(flSpreadGround, flCycleTime, FALSE);
}

void CM4A1::M4A1Fire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	m_bDelayFire = true;
	m_iShotsFired++;

	// 只有「上一枪之后扳机一直没松」才进入扫射（8/9/10）。
	// 所以按住后的第一发一定是单点动作 3/4/5，从第二发起才切到扫射。
	// m_bAttackHeld 只在 WeaponIdle（松手后每帧都会跑）里清掉，
	// 单点无论点多快都会松手、都会被清，永远走 3/4/5。
	const bool bSweepShot = m_bAttackHeld;
	if (bSweepShot)
		m_bStopFirePending = true;	// 扫射过的这一轮，结束时要补 11 号收枪帧

	m_bAttackHeld = true;

	// 精度累积：shots^3 / AccuracyFactor + AccuracyAdd，上限 AccuracyMax
	{
		const float flFactor = M4CFG_Float("AccuracyFactor");
		const float flAdd = M4CFG_Float("AccuracyAdd");
		const float flMax = M4CFG_Float("AccuracyMax");

		m_flAccuracy = (flFactor > 0.0f)
			? ((float)(m_iShotsFired * m_iShotsFired * m_iShotsFired) / flFactor) + flAdd
			: flAdd;

		if (m_flAccuracy > flMax)
			m_flAccuracy = flMax;
	}

	if (m_iClip <= 0)
	{
		// 一梭子把弹匣打空：这一轮连发结束，最后一发先补 11 号收枪动作。
		// 有备弹 → 收枪播完再自动换弹；没备弹 → 收枪播完就停这儿。
		if (m_bStopFirePending && !m_bStopAnimDone)
		{
			const float flStopTime = M4_Time("StopAnimTime");

			SendWeaponAnim(M4CFG_Int("StopAnim"), UseDecrement() != FALSE);

			m_bStopFirePending = false;
			m_bAttackHeld = false;
			m_bStopAnimDone = true;		// 这一次按住期间只补一次
			m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(flStopTime);
			return;
		}

		// 空仓但身上还有备弹：按着开火键不松也要自动换弹。
		// 原版逻辑只有在「没按开火键」时才走换弹分支，一直按着就会卡在空响不出弹。
		if (!m_fInReload && m_pPlayer->ammo_556nato > 0)
		{
			const duration_t flReloadTime = duration_t(M4_Time("ReloadTime"));

			// 先把攻击计时顶到换弹结束，避免按住不放时每帧重复触发 Reload()
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
			Reload();
			return;
		}

		// 弹匣、备弹全空：只出空枪音效，不换弹、不发任何动作（尤其不播 11）
		m_bStopFirePending = false;
		m_bAttackHeld = false;
		PlayEmptySound();
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(M4CFG_Float("EmptyCooldown"));

		return;
	}

	--m_iClip;
	const bool recoilOwn = recoil_engine::TryFire(m_pPlayer, FBitSet(m_pPlayer->pev->flags, FL_ONGROUND) != 0, bSweepShot, m_fInReload != 0);
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;

	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecDir;

	// 生化模式（ZB/ZBS）伤害也走 txt：DamageZB，默认值同普通模式
	float flDamage = M4CFG_Int("Damage");
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = M4CFG_Int("DamageZB");
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = M4CFG_Int("DamageZB");
#endif

	vecDir = m_pPlayer->FireBullets3(vecSrc, gpGlobals->v_forward, flSpread, 8192,
		M4CFG_Int("Penetration"), BULLET_PLAYER_556MM,
		flDamage, M4CFG_Float("RangeModifier"),
		m_pPlayer->pev, FALSE, m_pPlayer->random_seed);

	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	// bparam1 = 是否连发：客户端事件据此在 3/4/5（单点）和 8/9/10（连发）之间挑帧
	PLAYBACK_EVENT_FULL(flags, m_pPlayer->edict(), m_usFireM4A1, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), bSweepShot ? 1 : 0, FALSE);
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
	// 优先读 FireAnimTime，没写就退回旧键 FireIdleTime，再没写用 0.6 秒
	const float flFireAnim = M4_Time("FireAnimTime");
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	// 动作锁也推到开火动作结束：run 必须等这段过了才允许抢帧
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;	// 同一段硬锁：开火动作播完才允许蹲/跳切动作
	m_flNextCfgInspect = gpGlobals->time;
	pev->iuser2 = 1;	// 开火打断跑动帧，之后重新判定

	if (!recoilOwn)
	{
		float flKick[7];
		if (m_pPlayer->pev->velocity.Length2D() > 0)
		{
			M4_GetKick("KickBackWalking", flKick);
		}
		else if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		{
			M4_GetKick("KickBackNotOnGround", flKick);
		}
		else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		{
			M4_GetKick("KickBackDucking", flKick);
		}
		else
		{
			M4_GetKick("KickBackDefault", flKick);
		}

		KickBack(flKick[0], flKick[1], flKick[2], flKick[3], flKick[4], flKick[5], (int)flKick[6]);
	}
}

void CM4A1::Reload(void)
{
	if (!M4_HasCfg())
		return;	// 缺配置：不能换弹

	if (m_pPlayer->ammo_556nato <= 0)
		return;

	const duration_t flReloadTime = duration_t(M4_Time("ReloadTime"));
	const int iClip = M4CFG_Int("Clip");

	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	if (DefaultReload(iClip, M4CFG_Int("ReloadAnim"), flReloadTime))
	{
#ifndef CLIENT_DLL
		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = 1.84s;
			m_flTimeWeaponIdle = flReloadTime + duration_t(M4CFG_Float("IdlePadAfterReload"));
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
		m_pPlayer->SetAnimation(PLAYER_RELOAD);
#endif
			m_flAccuracy = M4CFG_Float("AccuracyBase");
		m_iShotsFired = 0;
		recoil_engine::Reloaded(m_pPlayer);
		m_bDelayFire = false;
		m_bStopFirePending = false;	// 换弹时不再补收枪帧

		// 换弹动作期间也不许 run 抢帧（DefaultReload 自己把 idle 计时写成 换弹时长+0.5）
		m_flNextRunIdle = gpGlobals->time + flReloadTime + duration_t(M4CFG_Float("IdlePadAfterReload"));
	}
}

void CM4A1::WeaponIdle(void)
{
	// 能走到这里说明这一帧没在开火（扳机已松），连发状态结束
	if (!(m_pPlayer->pev->button & IN_ATTACK))
	{
		m_bAttackHeld = false;
		m_bStopAnimDone = false;	// 松手了，下一次按住可以重新补收枪
	}

	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 持续开火结束（扳机一松）从 8/9/10 切到 11 号收枪动作，同一次按住只补一次。
	// 没弹药（弹匣、备弹都空）时不补：空响点一下不该出收枪帧。
	if (m_iClip <= 0 && m_pPlayer->ammo_556nato <= 0)
		m_bStopFirePending = false;

	if (m_bStopFirePending && !m_bStopAnimDone
			&& !(m_pPlayer->pev->button & IN_ATTACK))
	{
		const float flStopTime = M4_Time("StopAnimTime");

		SendWeaponAnim(M4CFG_Int("StopAnim"), UseDecrement() != FALSE);

		m_bStopFirePending = false;
		m_bStopAnimDone = true;
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStopTime);
		m_flNextRunIdle = gpGlobals->time + duration_t(flStopTime);	// 收枪动作期间不许 run 抢帧
		return;
	}

	// 跑动动作必须先于 m_flTimeWeaponIdle 的早退判断，否则开火后、待机计时里根本走不到这里。
	// 能不能抢帧由函数内部的「动作锁」m_flNextRunIdle 决定：开火/换弹/检视/掏枪都会把锁
	// 推到动作结束，锁没到期一律让开，所以开火动作不会被跑动帧切掉。
	if (HandleWeaponRunIdle(this, s_pszCfg, M4CFG_Int("IdleAnim"),
			m_flNextRunIdle, M4CFG_Int("RunIdleAnim"),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(M4_Time("IdleTime"));
	SendWeaponAnim(M4CFG_Int("IdleAnim"), UseDecrement() != FALSE);
}

void CM4A1::Inspect()
{
#ifndef CLIENT_DLL
	if (m_fInReload)
		return;

	// 公用检视：动作帧、时长、随机、开关全部读 weapon_m4a1.txt 的
	// InspectAnim / InspectTime / InspectRandom / InspectEnabled
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	// 真播了检视才补 run 锁：检视期间不许跑动/待机抢帧
	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}
}
