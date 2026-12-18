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
#include "decals.h"
#include "wpn_knife.h"
#include "moe_cfg.h"
#include "wpn_melee_run.h"
#include <stdlib.h>

// 近战武器 txt 配置（scripts/weapon_knife.txt）
// 所有键名大小写不敏感，缺省值 = 原版行为
#define KCFG_Int(k)			MCFG_Int(s_pszCfg, k, 0)
#define KCFG_Float(k)		MCFG_Float(s_pszCfg, k, 0.0f)
#define KCFG_Str(k)			MCFG_Str(s_pszCfg, k, "")
#define KCFG_Sec(k)			duration_t(KCFG_Float(k))

#ifndef CLIENT_DLL
#include "gamemode/mods.h"
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

#include "melee_shared.h"

#define KNIFE_BODYHIT_VOLUME 128
#define KNIFE_WALLHIT_VOLUME 512

const char *CKnife::s_pszCfg = "weapon_knife";

// 刀 txt 有两套写法：新键 VModel/PModel/WModel，老模板 v_model/p_model/w_model。
// 两套都认，先取新键、为空再取老键，避免“改了 txt 模型没变”。
static const char *KnifeModelKey( const char *pszNew, const char *pszOld )
{
	const char *v = MCFG_Str( "weapon_knife", pszNew, "" );

	if( v && v[0] )
		return v;

	v = MCFG_Str( "weapon_knife", pszOld, "" );

	return v ? v : "";
}


LINK_ENTITY_TO_CLASS(weapon_knife, CKnife)

enum knife_e
{
	KNIFE_IDLE,
	KNIFE_ATTACK1HIT,
	KNIFE_ATTACK2HIT,
	KNIFE_DRAW,
	KNIFE_STABHIT,
	KNIFE_STABMISS,
	KNIFE_MIDATTACK1HIT,
	KNIFE_MIDATTACK2HIT
};

enum knife_shield_e
{
	KNIFE_SHIELD_IDLE,
	KNIFE_SHIELD_SLASH,
	KNIFE_SHIELD_ATTACKHIT,
	KNIFE_SHIELD_DRAW,
	KNIFE_SHIELD_UPIDLE,
	KNIFE_SHIELD_UP,
	KNIFE_SHIELD_DOWN
};

void CKnife::Spawn(void)
{
	Precache();
	m_iId = WEAPON_KNIFE;
	m_iSwing = 0;
	m_bHeldAttack = false;
	m_bMeleeWindow = false;
	m_flMeleeWindowStart = gpGlobals->time;
	m_flMeleeWindowEnd = gpGlobals->time;
	m_iMeleeWindowKind = 0;
	m_flMeleeWindowDamage = 0;
	m_bSwingChain = false;
	m_flNextRunIdle = gpGlobals->time;
	{
		const char *pszWorld = KnifeModelKey("WModel", "w_model");

		if (pszWorld && pszWorld[0])
			SET_MODEL(ENT(pev), (char *)pszWorld);
	}

	m_iClip = WEAPON_NOCLIP;
	m_iWeaponState &= ~WPNSTATE_SHIELD_DRAWN;

	FallInit();
}

void CKnife::Precache(void)
{
	// 模型路径全部写在 scripts/weapon_knife.txt（VModel / PModel / WModel），cpp 不存路径
	{
		const char *pszView = KnifeModelKey("VModel", "v_model");
		const char *pszPlayer = KnifeModelKey("PModel", "p_model");
		const char *pszWorld = KnifeModelKey("WModel", "w_model");

		if (pszView && pszView[0])
			PRECACHE_MODEL((char *)pszView);

		// P 模型（别人看你手里那把 / 地上掉落时）也要预缓存，否则自定义模型别人那边看不到
		if (pszPlayer && pszPlayer[0])
			PRECACHE_MODEL((char *)pszPlayer);

		if (pszWorld && pszWorld[0])
			PRECACHE_MODEL((char *)pszWorld);
	}

	// 命中音只有一把，路径由 txt 的 HitSound 决定
	MeleePrecacheHitSound(s_pszCfg);
	// 挥空/切出音效由模型事件播放，服务端不再 precache
	// 刺中与挥中同一把命中音，StabSound 不再单独 precache
	// 墙体命中音暂时不用（交回引擎自带的材质冲击音 TEXTURETYPE_PlaySound）

	m_usKnife = PRECACHE_EVENT(1, (char *)KCFG_Str("FireEvent"));
}

int CKnife::GetItemInfo(ItemInfo *p)
{
	p->pszName = STRING(pev->classname);
	p->pszAmmo1 = NULL;
	p->iMaxAmmo1 = -1;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = KCFG_Int("Slot");
	p->iPosition = KCFG_Int("Position");
	p->iId = WEAPON_KNIFE;
	p->iFlags = 0;
	p->iWeight = KCFG_Int("Weight");

	return 1;
}
// 视图模型路径只从 txt 的 VModel 读取（留空 = 不设模型）
BOOL CKnife::Deploy(void)
{
	// 切出音效由模型事件播放，这里不再发声

	// 移速只认 txt：MaxSpeed 优先，没写就取 WalkSpeed，都没有就是 0
	m_fMaxSpeed = KCFG_Float("MaxSpeed");
	if (m_fMaxSpeed <= 0.0f)
		m_fMaxSpeed = KCFG_Float("WalkSpeed");
	m_iSwing = 0;
	m_iWeaponState &= ~WPNSTATE_SHIELD_DRAWN;
	m_flNextCfgInspect = gpGlobals->time + KCFG_Sec("DeployInspectDelay");

	// 部署期间 run 不接管；时长复用已有的 DeployInspectDelay，不另设新键
	const float flDrawTime = KCFG_Float("DeployInspectDelay");
	ResetMeleeRunIdle(this, m_flNextRunIdle, flDrawTime);
	m_pPlayer->m_bShieldDrawn = false;

	const BOOL bDeployed = DefaultDeploy((char *)KnifeModelKey("VModel", "v_model"), (char *)KnifeModelKey("PModel", "p_model"),
			KCFG_Int("DrawAnim"), "knife", UseDecrement() != FALSE);

	// 必须放在 DefaultDeploy 之后：它内部会把 m_flTimeWeaponIdle 写成 1.5s，
	// 部署时长与 run 门槛就对不上了（和手雷那次修的同一个坑）
	if (bDeployed)
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);

	return bDeployed;
}

void CKnife::Holster(int skiplocal)
{
	// 切枪就把还没开始/还没结束的命中窗口丢掉，避免切走后隔空打死人
	m_bMeleeWindow = false;
	SetThink(NULL);

	m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + KCFG_Sec("HolsterTime");
}

void CKnife::WeaponAnimation(int iAnimation)
{
	int flags;
#ifdef CLIENT_WEAPONS
	flags = FEV_NOTHOST;
#else
	flags = 0;
#endif

	PLAYBACK_EVENT_FULL(flags, ENT(m_pPlayer->pev), m_usKnife, 0, (float *)&g_vecZero, (float *)&g_vecZero, 0, 0,
		iAnimation, 2, 3, 4);
}

void FindHullIntersection(const Vector &vecSrc, TraceResult &tr, const float *pflMins, const float *pfkMaxs, edict_t *pEntity)
{
	TraceResult trTemp;
	float flDistance = 1000000;
	const float *pflMinMaxs[2] = { pflMins, pfkMaxs };
	Vector vecHullEnd = tr.vecEndPos;

	vecHullEnd = vecSrc + ((vecHullEnd - vecSrc) * 2);
	TRACE_LINE(vecSrc, vecHullEnd, dont_ignore_monsters, pEntity, &trTemp);

	if (trTemp.flFraction < 1)
	{
		tr = trTemp;
		return;
	}

	for (int i = 0; i < 2; i++)
	{
		for (int j = 0; j < 2; j++)
		{
			for (int k = 0; k < 2; k++)
			{
				Vector vecEnd;
				vecEnd.x = vecHullEnd.x + pflMinMaxs[i][0];
				vecEnd.y = vecHullEnd.y + pflMinMaxs[j][1];
				vecEnd.z = vecHullEnd.z + pflMinMaxs[k][2];

				TRACE_LINE(vecSrc, vecEnd, dont_ignore_monsters, pEntity, &trTemp);

				if (trTemp.flFraction < 1)
				{
					float flThisDistance = (trTemp.vecEndPos - vecSrc).Length();

					if (flThisDistance < flDistance)
					{
						tr = trTemp;
						flDistance = flThisDistance;
					}
				}
			}
		}
	}
}

void CKnife::PrimaryAttack(void)
{
	Swing(TRUE);
}

void CKnife::SetPlayerShieldAnim(void)
{
	// 盾牌已从全部武器移除
}

void CKnife::ResetPlayerShieldAnim(void)
{
	// 盾牌已从全部武器移除
}

bool CKnife::ShieldSecondaryFire(int up_anim, int down_anim)
{
	// 盾牌已从全部武器移除
	return false;
}

void CKnife::SecondaryAttack(void)
{
	// 伤害/音效按 StabHitDelay 走命中窗口逐帧判定
	Stab(TRUE);
}

void CKnife::StartMeleeWindow(int iKind, float flDamage, float flDelay, float flWindow)
{
#ifndef CLIENT_DLL
	if (!m_pPlayer)
		return;

	m_bMeleeWindow = true;
	m_iMeleeWindowKind = iKind;
	m_flMeleeWindowDamage = flDamage;

	m_flMeleeWindowStart = gpGlobals->time + duration_t(flDelay);
	m_flMeleeWindowEnd = m_flMeleeWindowStart + duration_t(flWindow < 0 ? 0 : flWindow);

	SetThink(&CKnife::MeleeWindowThink);
	pev->nextthink = m_flMeleeWindowStart;
#endif
}

void CKnife::MeleeWindowThink(void)
{
#ifndef CLIENT_DLL
	if (!m_bMeleeWindow || !m_pPlayer)
	{
		m_bMeleeWindow = false;
		return;
	}

	const time_point_t now = gpGlobals->time;

	// 窗口结束还没碰到人：这次就是真挥空
	if (now > m_flMeleeWindowEnd)
	{
		m_bMeleeWindow = false;
		return;
	}

	if (now < m_flMeleeWindowStart)
	{
		SetThink(&CKnife::MeleeWindowThink);
		pev->nextthink = m_flMeleeWindowStart;
		return;
	}

	const int iKind = m_iMeleeWindowKind;
	const float flRange = iKind ? KCFG_Float("StabRange") : KCFG_Float("SlashRange");

	// 每帧都用当下的眼位和朝向重扫，移动中的位移自然算进来了
	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecEnd = vecSrc + gpGlobals->v_forward * flRange;
	TraceResult tr;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, ENT(m_pPlayer->pev), &tr);

	if (tr.flFraction >= 1)
	{
		UTIL_TraceHull(vecSrc, vecEnd, dont_ignore_monsters, head_hull, ENT(m_pPlayer->pev), &tr);

		if (tr.flFraction < 1)
		{
			CBaseEntity *pHit = CBaseEntity::Instance(tr.pHit);

			if (!pHit || pHit->IsBSPModel())
				FindHullIntersection(vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, ENT(m_pPlayer->pev));
		}
	}

	CBaseEntity *pEntity = (tr.flFraction < 1) ? CBaseEntity::Instance(tr.pHit) : NULL;

	if (pEntity && pEntity->pev && !pEntity->IsBSPModel() && pEntity->pev->takedamage != DAMAGE_NO)
	{
		float flDamage = m_flMeleeWindowDamage;

		// 刺击的背刺倍率在真正命中的这一帧才算
		if (iKind == 1 && pEntity->IsPlayer())
		{
			Vector2D vec2LOS;
			Vector vecForward = gpGlobals->v_forward;

			UTIL_MakeVectors(pEntity->pev->angles);

			vec2LOS = vecForward.Make2D();
			vec2LOS = vec2LOS.Normalize();

			if (DotProduct(vec2LOS, gpGlobals->v_forward.Make2D()) > KCFG_Float("BackstabDot"))
				flDamage *= KCFG_Float("BackstabMultiplier");

			UTIL_MakeVectors(m_pPlayer->pev->v_angle);
		}

		ClearMultiDamage();
		pEntity->TraceAttack(m_pPlayer->pev, flDamage, gpGlobals->v_forward, &tr, DMG_NEVERGIB | DMG_BULLET);
		ApplyMultiDamage(m_pPlayer->pev, m_pPlayer->pev);

		m_vecHitSrc = vecSrc;
		m_trHit = tr;
		m_pPlayer->m_iWeaponVolume = KNIFE_BODYHIT_VOLUME;

		// 命中音与扣血同一帧
		if (pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE)
			MeleePlayHitSound(ENT(m_pPlayer->pev), s_pszCfg);

		m_bMeleeWindow = false;
		return;
	}

	// 窗口内继续逐帧扫
	SetThink(&CKnife::MeleeWindowThink);
	pev->nextthink = now + duration_t(0.01f);
#endif
}

void CKnife::Smack(void)
{
	// 刀痕（decal）暂时关闭，等以后再做；此处不再发 TE_DECAL/TE_WORLDDECAL
}

void CKnife::SwingAgain(void)
{
	Swing(FALSE);
}

void CKnife::WeaponIdle(void)
{
	// 松手（哪怕只是点按）就清掉“按住”标记，下次点按重新从第一套动作开始
	if (!(m_pPlayer->pev->button & IN_ATTACK))
		m_bHeldAttack = false;

	// 近战公用 run/待机处理（wpn_melee_run.cpp，照投掷物 wpn_run 的写法独立实现）
	if (HandleMeleeRunIdle(this, s_pszCfg, KCFG_Int("IdleAnim"),
			m_flNextRunIdle, KCFG_Int("RunIdleAnim")))
		return;

	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);

	if (m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	if (m_pPlayer->m_bShieldDrawn != true)
	{
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + KCFG_Sec("IdleTime");
		SendWeaponAnim(KCFG_Int("IdleAnim"), UseDecrement() != FALSE);
	}
}

int CKnife::Swing(int fFirst)
{
	BOOL fDidHit = FALSE;

	if (fFirst)
	{
		// m_bHeldAttack：上一次挥砍开始时左键是否按着 → 现在这次算长按接续
		m_bSwingChain = m_bHeldAttack;

		if (m_bSwingChain)
			m_iSwing = (m_iSwing + 1) % 2;
		else
			m_iSwing = 0;

		m_bHeldAttack = (m_pPlayer->pev->button & IN_ATTACK) ? true : false;
	}

	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecEnd = vecSrc + gpGlobals->v_forward * KCFG_Float("SlashRange");
	TraceResult tr;
	m_flNextCfgInspect = gpGlobals->time;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, ENT(m_pPlayer->pev), &tr);

	if (tr.flFraction >= 1)
	{
		UTIL_TraceHull(vecSrc, vecEnd, dont_ignore_monsters, head_hull, ENT(m_pPlayer->pev), &tr);

		if (tr.flFraction < 1)
		{
			CBaseEntity *pHit = CBaseEntity::Instance(tr.pHit);

			if (!pHit || pHit->IsBSPModel())
				FindHullIntersection(vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, ENT(m_pPlayer->pev));

			vecEnd = tr.vecEndPos;
		}
	}

	fDidHit = (tr.flFraction < 1) ? TRUE : FALSE;

	// 出手帧只负责动作、墙体音和冷却，扣血与命中音全交给命中窗口
	if (fFirst)
	{
		SendWeaponAnim(m_iSwing ? KCFG_Int("MidAttack2Anim")
			: KCFG_Int("MidAttack1Anim"), UseDecrement() != FALSE);

		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + KCFG_Sec("SlashCooldown");
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + KCFG_Sec("SlashCooldown");
		m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + KCFG_Sec("SlashIdleAfter");

#ifndef CLIENT_DLL
		m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	}

	CBaseEntity *pEntity = (tr.flFraction < 1) ? CBaseEntity::Instance(tr.pHit) : NULL;

	float flVol = 1;
#ifndef CLIENT_DLL
	int fHitWorld = TRUE;
#endif
	if (pEntity && pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE)
	{
		m_pPlayer->m_iWeaponVolume = KNIFE_BODYHIT_VOLUME;
		flVol = 0.1;
#ifndef CLIENT_DLL
		fHitWorld = FALSE;
#endif
	}

#ifndef CLIENT_DLL
	if (fHitWorld)
		TEXTURETYPE_PlaySound(&tr, vecSrc, vecSrc + (vecEnd - vecSrc) * 2, BULLET_PLAYER_CROWBAR);
#endif

	m_vecHitSrc = vecSrc;
	m_trHit = tr;
	m_pPlayer->m_iWeaponVolume = flVol * KNIFE_WALLHIT_VOLUME;

#ifndef CLIENT_DLL
	if (fFirst)
	{
		float flDamage = KCFG_Float("SlashDamage");

		if (m_flNextPrimaryAttack + KCFG_Sec("ComboWindow") < UTIL_WeaponTimeBase())
			flDamage = KCFG_Float("SlashDamageCombo");

		if (g_pModRunning->DamageTrack() == DT_ZB)
			flDamage *= KCFG_Float("ZBDamageMul");
		else if (g_pModRunning->DamageTrack() == DT_ZBS)
			flDamage *= KCFG_Float("ZBSDamageMul");

		StartMeleeWindow(0, flDamage,
			KCFG_Float("SlashHitDelay"), KCFG_Float("SlashHitWindow"));
	}
#endif

	SetPlayerShieldAnim();

	return fDidHit;
}

int CKnife::Stab(int fFirst)
{
	BOOL fDidHit = FALSE;
	UTIL_MakeVectors(m_pPlayer->pev->v_angle);
	Vector vecSrc = m_pPlayer->GetGunPosition();
	Vector vecEnd = vecSrc + gpGlobals->v_forward * KCFG_Float("StabRange");
	m_flNextCfgInspect = gpGlobals->time;
	TraceResult tr;
	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, ENT(m_pPlayer->pev), &tr);

	if (tr.flFraction >= 1)
	{
		UTIL_TraceHull(vecSrc, vecEnd, dont_ignore_monsters, head_hull, ENT(m_pPlayer->pev), &tr);

		if (tr.flFraction < 1)
		{
			CBaseEntity *pHit = CBaseEntity::Instance(tr.pHit);

			if (!pHit || pHit->IsBSPModel())
				FindHullIntersection(vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, ENT(m_pPlayer->pev));

			vecEnd = tr.vecEndPos;
		}
	}

	fDidHit = (tr.flFraction < 1) ? TRUE : FALSE;

	if (fFirst)
	{
		SendWeaponAnim(fDidHit ? KCFG_Int("StabHitAnim")
			: KCFG_Int("StabMissAnim"), UseDecrement() != FALSE);

		m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + KCFG_Sec("StabCooldown");
		m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + KCFG_Sec("StabCooldown");

#ifndef CLIENT_DLL
		m_pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
	}

	CBaseEntity *pEntity = (tr.flFraction < 1) ? CBaseEntity::Instance(tr.pHit) : NULL;

	float flVol = 1;
#ifndef CLIENT_DLL
	int fHitWorld = TRUE;
#endif
	if (pEntity && pEntity->Classify() != CLASS_NONE && pEntity->Classify() != CLASS_MACHINE)
	{
		m_pPlayer->m_iWeaponVolume = KNIFE_BODYHIT_VOLUME;
		flVol = 0.1;
#ifndef CLIENT_DLL
		fHitWorld = FALSE;
#endif
	}

#ifndef CLIENT_DLL
	if (fHitWorld)
		TEXTURETYPE_PlaySound(&tr, vecSrc, vecSrc + (vecEnd - vecSrc) * 2, BULLET_PLAYER_CROWBAR);
#endif

	m_vecHitSrc = vecSrc;
	m_trHit = tr;
	m_pPlayer->m_iWeaponVolume = flVol * KNIFE_WALLHIT_VOLUME;

#ifndef CLIENT_DLL
	if (fFirst)
	{
		float flDamage = KCFG_Float("StabDamage");

		if (g_pModRunning->DamageTrack() == DT_ZB)
			flDamage *= KCFG_Float("ZBDamageMul");
		else if (g_pModRunning->DamageTrack() == DT_ZBS)
			flDamage *= KCFG_Float("ZBSDamageMul");

		StartMeleeWindow(1, flDamage,
			KCFG_Float("StabHitDelay"), KCFG_Float("StabHitWindow"));
	}
#endif

	SetPlayerShieldAnim();

	return fDidHit;
}

void CKnife::ChangeModel()
{
	// 皮肤轮换已取消，视图模型由 txt 的 VModel 决定，这里只重新部署
	Deploy();
}

}
