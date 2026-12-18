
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
#include "wpn_awp.h"

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// ============================================================================
// AWP 配置表：scripts/weapon_awp.txt（键名与 M4A1 那套一致）
// 没有这个 txt 时这把枪整个不可用（不能掏出、不能开火、不能换弹）
// 开镜逻辑保持原版：90 -> 40 -> 10 -> 90
// ============================================================================
static const char *s_pszCfg = "weapon_awp";

#define CFG_Str(key)			MCFG_Str(s_pszCfg, key, "")
#define CFG_Int(key)			MCFG_Int(s_pszCfg, key, 0)
#define CFG_Float(key)			MCFG_Float(s_pszCfg, key, 0.0f)

// 动作序号（原版排布：0 待机 / 1~3 开火 / 4 换弹 / 5 掏枪 / 6 检视）
// 序号可在 txt 里用 DrawAnim / ReloadAnim / IdleAnim 覆盖
enum awp_e
{
	AWP_IDLE,		// 0
	AWP_SHOOT1,		// 1
	AWP_SHOOT2,		// 2
	AWP_SHOOT3,		// 3
	AWP_RELOAD,		// 4
	AWP_DRAW		// 5
};

static bool AWP_HasCfg()
{
	static int iState = -1;

	if (iState < 0)
		iState = MCFG_Exists(s_pszCfg) ? 1 : 0;

	return iState == 1;
}

static float AWP_Time(const char *pszKey)
{
	return MCFG_Float(s_pszCfg, pszKey, 0.0f);	// txt 没写就是 0
}

LINK_ENTITY_TO_CLASS(weapon_awp, CAWP)

void CAWP::Spawn(void)
{
	pev->classname = MAKE_STRING("weapon_awp");

	Precache();
	m_iId = WEAPON_AWP;
	SET_MODEL(ENT(pev), (char *)MCFG_Path(CFG_Str("WModel")));

	m_iDefaultAmmo = CFG_Int("Amount");
	m_iClip = 0;
	m_iShotsFired = 0;
	m_bDelayFire = true;

	pev->iuser2 = 1;
	m_flNextRunIdle = gpGlobals->time;
	m_flNextFireLock = gpGlobals->time;
	m_flLastFireTime = invalid_time_point;

	FallInit();
}

void CAWP::Precache(void)
{
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("VModel")));
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("PModel")));
	PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("WModel")));

	// 只保留两条音效：开火（客户端开火事件也用它）和开镜
	PRECACHE_SOUND((char *)MCFG_Path(CFG_Str("FireSound")));
	PRECACHE_SOUND((char *)MCFG_Path(CFG_Str("ZoomSound")));

	m_iShellId = m_iShell = PRECACHE_MODEL((char *)MCFG_Path(CFG_Str("ShellModel")));
	m_usFireAWP = PRECACHE_EVENT(1, (char *)CFG_Str("EventFile"));
}

int CAWP::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = (char *)CFG_Str("AmmoType");	// 弹药类型走 txt
	p->iMaxAmmo1 = CFG_Int("MaxAmmo");	// 备弹上限由 txt 的 MaxAmmo 决定
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = CFG_Int("Clip");
	p->iSlot = CFG_Int("Slot");
	p->iPosition = CFG_Int("Position");
	p->iId = m_iId = WEAPON_AWP;
	p->iFlags = 0;
	p->iWeight = CFG_Int("Weight");

	return 1;
}

BOOL CAWP::Deploy(void)
{
#ifndef CLIENT_DLL
	if (m_pPlayer->IsAlive())
		CheckWeapon(m_pPlayer, this);
#endif
	m_bDelayFire = true;
	iShellOn = 1;
	m_iShotsFired = 0;
	m_flNextCfgInspect = gpGlobals->time + duration_t(AWP_Time("InspectReadyTime"));

	if (!AWP_HasCfg())
		return FALSE;

	const float flDrawTime = AWP_Time("DrawAnimTime");

	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	if (DefaultDeploy((char *)MCFG_Path(CFG_Str("VModel")),
	                 (char *)MCFG_Path(CFG_Str("PModel")),
	                 CFG_Int("DrawAnim"), "rifle", UseDecrement() != FALSE))
	{
		// 抬枪时间由 txt 的 DrawAnimTime 决定（DefaultDeploy 里原本写死 0.75s）
		m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(AWP_Time("ZoomReadyTime"));
		m_flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);

		return TRUE;
	}

	return FALSE;
}

// 开镜 / 退镜：fov 瞬时切换（跟原版一致），"收缩感"由客户端 HUD 的镜图缩放动画负责
void CAWP::SecondaryAttack(void)
{
	// 换弹期间不允许开镜（原版 AWP 也这样）。这条同时挡住“最后一发刚退镜，
	// 右键在下一帧又把它顶回镜里”。
	if (m_fInReload)
		return;

	const int iFov1 = CFG_Int("ZoomFov1");
	const int iFov2 = CFG_Int("ZoomFov2");
	const int iFovDefault = 90;

	int iTarget;

	switch (m_pPlayer->m_iFOV)
	{
		case 90: iTarget = iFov1; break;
		case 40: iTarget = iFov2; break;
		default: iTarget = iFovDefault; break;
	}

	// 倍率逻辑立即生效；画面的"前后拉动"由客户端 HUD 在拿到的目标 FOV 上做缓动插值
	m_pPlayer->m_iFOV = m_pPlayer->pev->fov = iTarget;

	m_pPlayer->ResetMaxSpeed();
	EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_ITEM, MCFG_Path(CFG_Str("ZoomSound")), 0.2, 2.4);
	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(AWP_Time("ZoomTime"));
}


// 每帧检查两件事：
//  1) 拉栓期间按 R 也能换弹（但必须先松开开火键，按住开火时 R 不响应）；
//  2) 弹匣空、手还按着开火键、有备弹，就自动换弹（不等松手、不再空枪连响）。
// 换弹动作 + 音效由 Reload()/DefaultReload 负责，跟按 R 完全一致。
void CAWP::ItemPostFrame(void)
{
	// 按 R 换弹：必须松开开火键才响应（按住开火时按 R 不换弹）
	if (!m_fInReload && m_pPlayer
		&& !(m_pPlayer->pev->button & IN_ATTACK)
		&& (m_pPlayer->pev->button & IN_RELOAD)
		&& m_pPlayer->ammo_338mag > 0
		&& m_iClip < CFG_Int("Clip"))
	{
		Reload();
		m_pPlayer->pev->button &= ~IN_RELOAD;	// 避免基类再过一遍
	}

	if (!m_fInReload && m_iClip <= 0 && m_pPlayer
		&& (m_pPlayer->pev->button & IN_ATTACK)
		&& m_pPlayer->ammo_338mag > 0
		&& m_flNextPrimaryAttack <= UTIL_WeaponTimeBase())
	{
		Reload();
		m_pPlayer->pev->button &= ~IN_ATTACK;	// 这一帧别让基类再走开火 / 空枪分支
	}

	CBasePlayerWeapon::ItemPostFrame();
}

void CAWP::PrimaryAttack(void)
{
	if (!AWP_HasCfg())
		return;

	// 正在换弹：什么都不做（换弹动画已经在放，别被空枪逻辑打断）
	if (m_fInReload)
		return;

	const float flSpreadAir = CFG_Float("SpreadAir");
	const float flSpreadRun = CFG_Float("SpreadRun");
	const float flSpreadWalk = CFG_Float("SpreadWalk");
	const float flSpreadDuck = CFG_Float("SpreadDuck");
	// 原版基础散布是 0.001（真空中几乎零散布），txt 里写 0 也允许，所以这里不套通用的 >0 保护
	const float flSpreadStand = CFG_Float("SpreadStand");

	float flSpread;

	if (!FBitSet(m_pPlayer->pev->flags, FL_ONGROUND))
		flSpread = flSpreadAir;
	else if (m_pPlayer->pev->velocity.Length2D() > CFG_Float("RunSpeedThreshold"))
		flSpread = flSpreadRun;
	else if (m_pPlayer->pev->velocity.Length2D() > CFG_Float("WalkSpeedThreshold"))
		flSpread = flSpreadWalk;
	else if (FBitSet(m_pPlayer->pev->flags, FL_DUCKING))
		flSpread = flSpreadDuck;
	else
		flSpread = flSpreadStand;

	AWPFire(flSpread, duration_t(AWP_Time("ShootCycle")), FALSE);
}

void CAWP::AWPFire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim)
{
	// 开镜状态开火会先退镜，松开后由 m_bResumeZoom 恢复
	if (m_pPlayer->m_iFOV != 90)
	{
		m_pPlayer->m_bResumeZoom = true;
		m_pPlayer->m_iLastZoom = m_pPlayer->m_iFOV;
		m_pPlayer->m_iFOV = m_pPlayer->pev->fov = 90;
	}
	else
	{
		// 没开镜：子弹偏得更多
		flSpread += CFG_Float("SpreadUnzoomed");
	}

	if (m_iClip <= 0)
	{
		// 换弹由 ItemPostFrame 每帧兜着（见下面的重写），这里只响空枪提示
		if (m_fFireOnEmpty)
		{
			PlayEmptySound();
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.2s;
		}
		else
		{
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.2s;
		}

		return;
	}

	m_iClip--;
	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;
#ifndef CLIENT_DLL
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);

	m_pPlayer->m_flEjectBrass = gpGlobals->time + duration_t(AWP_Time("EjectBrassTime"));
	m_pPlayer->m_iWeaponVolume = BIG_EXPLOSION_VOLUME;
	m_pPlayer->m_iWeaponFlash = NORMAL_GUN_FLASH;
	m_flNextCfgInspect = gpGlobals->time;

	float flDamage = CFG_Float("Damage");
#ifndef CLIENT_DLL
	if (g_pModRunning->DamageTrack() == DT_ZB)
		flDamage = CFG_Float("DamageZB");
	else if (g_pModRunning->DamageTrack() == DT_ZBS)
		flDamage = CFG_Float("DamageZB");
#endif

	Vector vecDir = FireBullets3(m_pPlayer->GetGunPosition(), gpGlobals->v_forward, flSpread, 8192,
		CFG_Int("Penetration"), BULLET_PLAYER_338MAG, flDamage,
		CFG_Float("RangeModifier"), m_pPlayer->pev, TRUE, m_pPlayer->random_seed);

	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, ENT(m_pPlayer->pev), m_usFireAWP, 0, (float *)&g_vecZero, (float *)&g_vecZero, vecDir.x, vecDir.y, (int)(m_pPlayer->pev->punchangle.x * 100), (int)(m_pPlayer->pev->punchangle.y * 100), FALSE, FALSE);
	m_flLastFireTime = gpGlobals->time;

	// 打空弹匣这一发：还有备弹就把开火间隔归零（立刻能接换弹），
	// 备弹也空了就按正常 ShootCycle 走（不会被空枪连点绕过拉栓）
	duration_t flRealCycle = flCycleTime;
	if (m_iClip <= 0 && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] > 0)
	{
		flRealCycle = 0s;
		// 这一发马上就能换弹：若还让“射击循环一到就回镜”，回镜会在同一帧发生，
		// 看起来像镜子从没关过（右键左键同时按尤其明显）。最后一发不自动回镜，
		// 想再开镜自己按右键（Reload 里会按 txt 的 ZoomFov2 处理开镜状态）。
		m_pPlayer->m_bResumeZoom = false;
	}

	m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + flRealCycle;
	// 最后一发的退镜不能被紧接着的右键又顶回镜里（同一帧、下一帧都算）
	if (m_iClip <= 0 && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] > 0)
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.5s;
	else
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flRealCycle;

#ifndef CLIENT_DLL
	if (!m_iClip && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		m_pPlayer->SetSuitUpdate("!HEV_AMO0", FALSE, 0);
#endif

	const float flFireAnim = AWP_Time("FireAnimTime");
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flFireAnim);
	m_flNextRunIdle = gpGlobals->time + duration_t(flFireAnim);
	m_flNextFireLock = m_flNextRunIdle;
	pev->iuser2 = 1;

	m_pPlayer->pev->punchangle.x -= CFG_Float("PunchKick");
}

void CAWP::Reload(void)
{
	if (!AWP_HasCfg())
		return;

	if (m_pPlayer->ammo_338mag <= 0)
		return;

	const duration_t flReloadTime = duration_t(AWP_Time("ReloadTime"));
	m_flNextCfgInspect = gpGlobals->time + flReloadTime;

	if (DefaultReload(CFG_Int("Clip"), CFG_Int("ReloadAnim"), flReloadTime))
	{
		m_flNextRunIdle = gpGlobals->time + flReloadTime + 0.5s;
#ifndef CLIENT_DLL
		m_pPlayer->SetAnimation(PLAYER_RELOAD);
		if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
		{
			m_pPlayer->m_flNextAttack = flReloadTime;
			m_flTimeWeaponIdle = flReloadTime + 0.5s;
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + flReloadTime;
		}
#endif
		// 换弹顺序和原版一致：开镜状态下换弹会先退镜。
		// 这里直接落 FOV（换弹期间 SecondaryAttack 被禁了，不能再借它退镜）
		if (m_pPlayer->m_iFOV != 90)
		{
			m_pPlayer->m_iFOV = m_pPlayer->pev->fov = 90;
			m_pPlayer->m_bResumeZoom = false;
			m_pPlayer->ResetMaxSpeed();
			EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_ITEM, MCFG_Path(CFG_Str("ZoomSound")), 0.2, 2.4);
			m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + duration_t(AWP_Time("ZoomTime"));
		}
	}
}

void CAWP::WeaponIdle(void)
{
	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	// 跑动动作交给公用模块：RunEnabled=1 才接管，开火/换弹动作没播完时硬锁
	if (HandleWeaponRunIdle(this, s_pszCfg, CFG_Int("IdleAnim"),
			m_flNextRunIdle, CFG_Int("RunIdleAnim"),
			gpGlobals->time < m_flNextFireLock ? true : false))
		return;

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	if (m_iClip)
	{
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(AWP_Time("IdleTime"));
		SendWeaponAnim(CFG_Int("IdleAnim"), UseDecrement() != FALSE);
	}
}

float CAWP::GetMaxSpeed(void)
{
	// 持枪移速：开镜走 WalkSpeedZoom，不开镜走 WalkSpeed；没写就沿用原版
	if (m_pPlayer->m_iFOV == 90)
		return CFG_Float("WalkSpeed");

	return CFG_Float("WalkSpeedZoom");
}

void CAWP::Inspect()
{
#ifndef CLIENT_DLL
	if (m_fInReload)
		return;

	// 公用检视：InspectAnim / InspectTime / InspectRandom / InspectEnabled 读 txt
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	if (m_flNextCfgInspect > flBefore)
	{
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + (m_flNextCfgInspect - gpGlobals->time);
		m_flNextRunIdle = m_flNextCfgInspect;	// 检视期间不许 run 抢帧
	}
#endif
}

}
