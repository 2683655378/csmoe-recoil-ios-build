#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "wpn_melee_run.h"
#include "../moe_cfg.h"

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

bool HandleMeleeRunIdle(CBasePlayerWeapon *pWeapon, const char *pszCfg, int iIdleAnim,
		time_point_t &flNextRunIdle, int iDefaultRunAnim)
{
	if (!pWeapon || !pWeapon->m_pPlayer || !pszCfg)
		return false;

	// 不写 RunEnabled 或写 0 都不接管（必须显式配 RunEnabled: 1）
	if (MCFG_Int(pszCfg, "RunEnabled", 0) <= 0)
		return false;

	// 攻击动作还在播（主攻击冷却没走完）：吞掉本次 idle，按下移动键也不会把挥砍/刺击顶成跑动帧
	// 冷却走完再交给下面正常接管，所以只影响「动作还没播完」这一小段
	if (pWeapon->m_flNextPrimaryAttack > UTIL_WeaponTimeBase())
	{
		// 关键：把状态标记退回到“非跑动”。否则跑动中出刀时 iuser2 仍是 2，
		// 冷却结束后 bMoving 分支会认为“跑动序列已经发过”，永远不再补发，就卡在攻击尾帧
		pWeapon->pev->iuser2 = 1;
		return true;
	}

	// 蹲下 / 腾空：不允许接 run。
	// 这里不看按键，直接看玩家自身的 FL_DUCKING / FL_ONGROUND，所以「按着移动键同时蹲或跳」也拦得住。
	// FL_DUCKING 要等蹲下动作蹲实了才置位，所以同时认 IN_DUCK 按键，按下那一帧就切待机
	const bool bCrouch = FBitSet(pWeapon->m_pPlayer->pev->flags, FL_DUCKING)
		|| (pWeapon->m_pPlayer->pev->button & IN_DUCK) ? true : false;

	// 起跳那一帧 FL_ONGROUND 还在，补一个 IN_JUMP + 向上速度，跳起来立刻切待机
	const bool bAirborne = !FBitSet(pWeapon->m_pPlayer->pev->flags, FL_ONGROUND)
		|| (pWeapon->m_pPlayer->pev->button & IN_JUMP)
		|| pWeapon->m_pPlayer->pev->velocity.z > 60.0f ? true : false;

	if (bCrouch || bAirborne)
	{
		const int iRunAnimNow = MCFG_Int(pszCfg, "RunIdleAnim", iDefaultRunAnim);

		// 只要当前不是「已经停在待机帧」，就立刻切待机。
		// 掏出（部署）播到一半按蹲/跳也当帧切掉，不再傻等部署播完。
		const bool bIdleNow = pWeapon->pev->iuser2 == 1
			&& pWeapon->m_pPlayer->pev->weaponanim == iIdleAnim;

		if (!bIdleNow)
		{
			pWeapon->SendWeaponAnim(iIdleAnim, pWeapon->UseDecrement() != FALSE);
			pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase()
				+ duration_t(MCFG_Float(pszCfg, "IdleTime", 20.0f));
			flNextRunIdle = gpGlobals->time;	// 清部署门槛，站起来/落地立刻能接 run
		}
		(void)iRunAnimNow;

		pWeapon->pev->iuser2 = 1;	// 状态退回“非跑动”，站起来/落地后才能重新接 run
		return true;
	}

	// 部署（掏出）动画还没播完：吞掉本次 idle，既不切 run 也不让待机顶掉掏出序列
	if (gpGlobals->time < flNextRunIdle)
		return true;

	const int iMoveButtons = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT;
	const bool bMoving = (pWeapon->m_pPlayer->pev->button & iMoveButtons) != 0;
	const int iRunAnim = MCFG_Int(pszCfg, "RunIdleAnim", iDefaultRunAnim);
	const float flRepeat = 0.0f;	// RunIdleTime 已废弃，固定 0

	if (bMoving)
	{
		// 静止 -> 跑动：跑动序列只发一次，之后靠模型 sequence 自己 loop
		if (pWeapon->pev->iuser2 != 2)
		{
			pWeapon->SendWeaponAnim(iRunAnim, pWeapon->UseDecrement() != FALSE);
			pWeapon->pev->iuser2 = 2;

			flNextRunIdle = gpGlobals->time;
			pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase();
			return true;
		}

		return true;
	}

	// 松键 -> 回待机。两种情形都要显式发待机帧：
	//   1) 刚从跑动切回静止（iuser2 == 2）
	//   2) 当前还挂着部署(draw)帧 —— 部署门槛和 DefaultDeploy 的计时不一致时会卡在这里，
	//      表现就是「停下又掏了一次刀」
	const int iDrawAnim = MCFG_Int(pszCfg, "DrawAnim", -1);
	const bool bDrawStuck = (iDrawAnim >= 0 && pWeapon->m_pPlayer->pev->weaponanim == iDrawAnim);

	if (pWeapon->pev->iuser2 != 1 || bDrawStuck)
	{
		pWeapon->pev->iuser2 = 1;
		pWeapon->SendWeaponAnim(iIdleAnim, pWeapon->UseDecrement() != FALSE);
		pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase()
			+ duration_t(MCFG_Float(pszCfg, "IdleTime", 20.0f));

		flNextRunIdle = gpGlobals->time;	// 清掉部署门槛，别再吞掉待机
		return true;
	}

	return false;
}

void ResetMeleeRunIdle(CBasePlayerWeapon *pWeapon, time_point_t &flNextRunIdle, float flDeploySeconds)
{
	if (!pWeapon)
		return;

	pWeapon->pev->iuser2 = 1;

	if (flDeploySeconds > 0.0f)
		flNextRunIdle = gpGlobals->time + duration_t(flDeploySeconds);
	else
		flNextRunIdle = gpGlobals->time;
}
}
