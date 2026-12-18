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
#include "hltv.h"
#include "gamerules.h"
#include "moe_cfg.h"
#include "wpn_run.h"
#include "wpn_c4.h"

#ifndef CLIENT_DLL
#include "bot_include.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//#define C4MADNESS

// ============================================================================
// C4 配置表：和投掷物同一套 scripts/<名字>.txt（moe_cfg 解析，Key: Value）
// 文件：scripts/weapon_c4.txt
// 模型 / 帧号 / 时长 / 音效 都可改 txt，改完重进地图生效；未写的字段用下面默认值
// ============================================================================
static const char *s_pszCfg = "weapon_c4";

#define C4CFG_Str(key)		MCFG_Str(s_pszCfg, key, "")
#define C4CFG_Int(key)		MCFG_Int(s_pszCfg, key, 0)
#define C4CFG_Float(key)	MCFG_Float(s_pszCfg, key, 0.0f)
#ifdef CLIENT_DLL
extern bool g_bInBombZone;
#endif

enum c4_e
{
	C4_IDLE1,
	C4_DRAW,
	C4_DROP,
	C4_ARM
};

// 帧号统一从 txt 取，没写就用枚举默认值
static int C4_Anim(const char *pszKey)
{
	return MCFG_Int(s_pszCfg, pszKey, 0);	// 帧号只认 txt
}

LINK_ENTITY_TO_CLASS(weapon_c4, CC4)

float CC4::GetMaxSpeed(void)
{
	// 持 C4 时的移速：txt 的 WalkSpeed，没写就是原版 250
	const float flSpeed = C4CFG_Float("WalkSpeed");

	return flSpeed;	// 没写就是 0
}

void CC4::Spawn(void)
{
	Precache();

	SET_MODEL(ENT(pev), (char *)C4CFG_Str("WModel"));

	pev->frame = 0;
	pev->body = 3;
	pev->sequence = 0;
	pev->framerate = 0;

	m_iId = WEAPON_C4;
	m_iDefaultAmmo = C4CFG_Int("Amount");
	m_bStartedArming = false;
	m_fArmedTime = invalid_time_point;

	// run 状态复位：iuser2 = 1 表示静止待机
	pev->iuser2 = 1;
	m_flNextRunIdle = gpGlobals->time;

	if (!FStringNull(pev->targetname))
	{
		pev->effects |= EF_NODRAW;
		DROP_TO_FLOOR(ENT(pev));
		return;
	}

	FallInit();
	SetThink(&CBasePlayerItem::FallThink);
	pev->nextthink = invalid_time_point + UTIL_WeaponTimeBase() + duration_t(C4CFG_Float("FallThinkDelay"));
}

void CC4::Precache(void)
{
	PRECACHE_MODEL((char *)C4CFG_Str("VModel"));
	PRECACHE_MODEL((char *)C4CFG_Str("PModel"));
	PRECACHE_MODEL((char *)C4CFG_Str("WModel"));

	PRECACHE_SOUND((char *)C4CFG_Str("ClickSound"));
	PRECACHE_SOUND((char *)C4CFG_Str("PlantSound"));
}

int CC4::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = (char *)C4CFG_Str("AmmoType");
	p->iMaxAmmo1 = MAX_AMMO_C4;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = C4CFG_Int("Slot");
	p->iPosition = C4CFG_Int("Position");
	p->iId = m_iId = WEAPON_C4;
	p->iWeight = C4CFG_Int("Weight");
	p->iFlags = ITEM_FLAG_LIMITINWORLD | ITEM_FLAG_EXHAUSTIBLE;

	return 1;
}

BOOL CC4::Deploy(void)
{
	pev->body = 0;
	m_bStartedArming = false;
	m_fArmedTime = invalid_time_point;

	if (m_pPlayer->HasShield() != false)
	{
		m_bHasShield = true;
		m_pPlayer->pev->gamestate = 1;
	}

	const int iDrawAnim = C4_Anim("DrawAnim");

	float flDrawTime = C4CFG_Float("DrawAnimTime");

	if (flDrawTime <= 0.0f)
		flDrawTime = 0.75f;

	// run 状态复位（切枪回来即便还在移动，也能立刻重新播 run 帧）
	ResetWeaponRunIdle(this, m_flNextRunIdle, flDrawTime);

	BOOL bDeployed = DefaultDeploy((char *)C4CFG_Str("VModel"),
			(char *)C4CFG_Str("PModel"),
			iDrawAnim, "c4", UseDecrement() != FALSE);

	if (bDeployed)
	{
		m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
		// 掏出播完这一刻就交给 run/待机判定
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	}

	return bDeployed;
}

void CC4::Holster(int skiplocal)
{
	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + duration_t(C4CFG_Float("HolsterTime"));
	m_bStartedArming = false;

	if (!m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType])
	{
		m_pPlayer->pev->weapons &= ~(1 << WEAPON_C4);
		DestroyItem();
	}

	if (m_bHasShield == true)
	{
		m_pPlayer->pev->gamestate = 0;
		m_bHasShield = false;
	}
}

void CC4::PrimaryAttack(void)
{
	if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		return;

#ifndef CLIENT_DLL
	BOOL onBombZone = m_pPlayer->m_signals.GetState() & SIGNAL_BOMB;
#else
	BOOL onBombZone = g_bInBombZone;
#endif
	BOOL onGround = m_pPlayer->pev->flags & FL_ONGROUND;

	if (!m_bStartedArming)
	{
#ifndef C4MADNESS
		if (!onBombZone)
		{
			ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#C4_Plant_At_Bomb_Spot");
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(C4CFG_Float("DenyCooldown"));
			return;
		}

		if (!onGround)
		{
			ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#C4_Plant_Must_Be_On_Ground");
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 1s;
			return;
		}
#endif
		m_bStartedArming = true;
		m_bBombPlacedAnimation = false;

		const float flArmTime = C4CFG_Float("ArmTime");

		m_fArmedTime = gpGlobals->time + duration_t(flArmTime);
		SendWeaponAnim(C4_Anim("ArmAnim"), UseDecrement() != FALSE);
#ifndef CLIENT_DLL
		g_engfuncs.pfnSetClientMaxspeed(ENT(m_pPlayer->pev), 1);
		m_pPlayer->SetAnimation(PLAYER_ATTACK1);
		m_pPlayer->SetProgressBarTime((int)flArmTime);
#endif
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(C4CFG_Float("ArmStartCooldown"));
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(RANDOM_FLOAT(
				C4CFG_Float("IdleMinTime"), C4CFG_Float("IdleMaxTime")));
	}
	else
	{
#ifndef C4MADNESS
		if (!onGround || !onBombZone)
		{
			if (onBombZone)
				ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#C4_Plant_Must_Be_On_Ground");
			else
				ClientPrint(m_pPlayer->pev, HUD_PRINTCENTER, "#C4_Arming_Cancelled");

			m_bStartedArming = false;
			m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(C4CFG_Float("ArmCancelCooldown"));
#ifndef CLIENT_DLL
			m_pPlayer->ResetMaxSpeed();
			m_pPlayer->SetProgressBarTime(0);
			m_pPlayer->SetAnimation(PLAYER_HOLDBOMB);
#endif
			if (m_bBombPlacedAnimation == true)
				SendWeaponAnim(C4_Anim("DrawAnim"), UseDecrement() != FALSE);
			else
				SendWeaponAnim(C4_Anim("IdleAnim"), UseDecrement() != FALSE);

			return;
		}
#endif
		if (gpGlobals->time > m_fArmedTime)
		{
			if (m_bStartedArming == true)
			{
				m_bStartedArming = false;
				m_fArmedTime = invalid_time_point;
				m_pPlayer->m_bHasC4 = false;

				Broadcast("BOMBPL");
#ifndef CLIENT_DLL

				if (pev->speed != 0 && g_pGameRules)
					g_pGameRules->m_iC4Timer = (int)pev->speed * 1s;

				CGrenade *pGrenade = CGrenade::ShootSatchelCharge(m_pPlayer->pev, m_pPlayer->pev->origin, Vector(0, 0, 0));

				MESSAGE_BEGIN(MSG_SPEC, SVC_DIRECTOR);
				WRITE_BYTE(9);
				WRITE_BYTE(DRC_CMD_EVENT);
				WRITE_SHORT(ENTINDEX(m_pPlayer->edict()));
				WRITE_SHORT(0);
				WRITE_LONG(11 | DRC_FLAG_FACEPLAYER);
				MESSAGE_END();

				MESSAGE_BEGIN(MSG_ALL, gmsgBombDrop);
				WRITE_COORD(pGrenade->pev->origin.x);
				WRITE_COORD(pGrenade->pev->origin.y);
				WRITE_COORD(pGrenade->pev->origin.z);
				WRITE_BYTE(1);
				MESSAGE_END();
				UTIL_ClientPrintAll(HUD_PRINTCENTER, "#Bomb_Planted");

				// 通知 bot：炸弹已安放。缺这句时 CCBotManager::m_isBombPlanted 永远是 false，
				// CT 的 DefuseBombState 每帧都会判定"炸弹已拆"而立刻退出，bot 就永远拆不了包
				if (TheBots != NULL)
					TheBots->OnEvent(EVENT_BOMB_PLANTED, m_pPlayer, pGrenade);

				// 安放完成广播（含安放者 entity index）：客户端据此只给本人弹 badge_c4
				MESSAGE_BEGIN(MSG_ALL, gmsgC4Planted);
				WRITE_BYTE(ENTINDEX(m_pPlayer->edict()));
				MESSAGE_END();

				UTIL_LogPrintf("\"%s<%i><%s><TERRORIST>\" triggered \"Planted_The_Bomb\"\n", STRING(m_pPlayer->pev->netname), GETPLAYERUSERID(m_pPlayer->edict()), GETPLAYERAUTHID(m_pPlayer->edict()));
				g_pGameRules->m_bBombDropped = false;

#endif
				EMIT_SOUND(ENT(pev), CHAN_WEAPON, (char *)C4CFG_Str("PlantSound"), VOL_NORM, ATTN_NORM);

				m_pPlayer->pev->body = 0;
#ifndef CLIENT_DLL
				m_pPlayer->ResetMaxSpeed();
				m_pPlayer->SetBombIcon(FALSE);
#endif
				m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType]--;

				if (!m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType])
				{
					RetireWeapon();
					return;
				}
			}
		}
		else
		{
			if (gpGlobals->time >= m_fArmedTime - duration_t(C4CFG_Float("DropAnimTime")))
			{
				if (m_bBombPlacedAnimation == false)
				{
					m_bBombPlacedAnimation = true;
					SendWeaponAnim(C4_Anim("DropAnim"), UseDecrement() != FALSE);
#ifndef CLIENT_DLL
					m_pPlayer->SetAnimation(PLAYER_HOLDBOMB);
#endif
				}
			}
		}
	}

	m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(C4CFG_Float("IdleAttackCooldown"));
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(RANDOM_FLOAT(
			C4CFG_Float("IdleMinTime"), C4CFG_Float("IdleMaxTime")));
}

void CC4::Inspect()
{
#ifndef CLIENT_DLL
	// 公用检视：动作帧、时长、随机、开关全读 weapon_c4.txt
	const time_point_t flBefore = m_flNextCfgInspect;

	CBasePlayerWeapon::Inspect();

	// 真播了检视才补 run 锁：检视期间不许跑动/待机抢帧
	if (m_flNextCfgInspect > flBefore)
		m_flNextRunIdle = m_flNextCfgInspect;
#endif
}

void CC4::WeaponIdle(void)
{
	// 正在安放：这段时间 idle 完全交给安放流程，run 不许抢
	// （安放中玩家被锁速，本来也动不了；这里断掉是为了不打断进度条动画）
	if (m_bStartedArming == true)
	{
		m_bStartedArming = false;
		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 1s;
#ifndef CLIENT_DLL
		m_pPlayer->ResetMaxSpeed();
		m_pPlayer->SetProgressBarTime(0);
#endif

		if (m_bBombPlacedAnimation == true)
			SendWeaponAnim(C4_Anim("DrawAnim"), UseDecrement() != FALSE);
		else
			SendWeaponAnim(C4_Anim("IdleAnim"), UseDecrement() != FALSE);

		return;
	}

	// 移动 run 动作：和投掷物/近战共用 HandleWeaponRunIdle，
	// 由 scripts/weapon_c4.txt 的 RunEnabled / RunIdleAnim / RunIdleTime 驱动
	if (HandleWeaponRunIdle(this, s_pszCfg, C4_Anim("IdleAnim"), m_flNextRunIdle, 0))
		return;

	if (m_flTimeWeaponIdle <= UTIL_WeaponTimeBase())
	{
		if (m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		{
			RetireWeapon();
			return;
		}

		// 待机动作：只发一个 idle 帧（原来先 DRAW 再 IDLE1 会看到一下掏出动作）
		SendWeaponAnim(C4_Anim("IdleAnim"), UseDecrement() != FALSE);
	}
}

void CC4::KeyValue(KeyValueData *pkvd)
{
	if (FStrEq(pkvd->szKeyName, "detonatedelay"))
	{
		pev->speed = atof(pkvd->szValue);
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "detonatetarget"))
	{
		pev->noise1 = ALLOC_STRING(pkvd->szValue);
		pkvd->fHandled = TRUE;
	}
	else if (FStrEq(pkvd->szKeyName, "defusetarget"))
	{
		pev->target = ALLOC_STRING(pkvd->szValue);
		pkvd->fHandled = TRUE;
	}
	else
		CBaseEntity::KeyValue(pkvd);
}

void CC4::Use(CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value)
{
	if (m_pPlayer)
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex(1);

	if (pPlayer)
	{
		edict_t *target = pPlayer->m_pentCurBombTarget;
		pPlayer->m_pentCurBombTarget = NULL;

#ifndef CLIENT_DLL
		if (pev->speed != 0 && g_pGameRules)
			g_pGameRules->m_iC4Timer = (int)pev->speed * 1s;
#endif

		EMIT_SOUND(ENT(pev), CHAN_WEAPON, (char *)C4CFG_Str("PlantSound"), VOL_NORM, ATTN_NORM);
		CGrenade::ShootSatchelCharge(m_pPlayer->pev, m_pPlayer->pev->origin, Vector(0, 0, 0));
		CGrenade *pGrenade = NULL;

		while ((pGrenade = (CGrenade *)UTIL_FindEntityByClassname(pGrenade, "grenade")) != NULL)
		{
			if (pGrenade->m_bIsC4 && pGrenade->m_flNextFreq == gpGlobals->time)
			{
				pGrenade->pev->target = pev->target;
				pGrenade->pev->noise1 = pev->noise1;
				break;
			}
		}

		pPlayer->m_pentCurBombTarget = target;
		SUB_Remove();
	}
}
}