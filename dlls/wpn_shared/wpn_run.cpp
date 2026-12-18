#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "wpn_run.h"
#include "../moe_cfg.h"

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

bool HandleWeaponRunIdle(CBasePlayerWeapon *pWeapon, const char *pszCfg, int iIdleAnim,
		time_point_t &flNextRunIdle, int iDefaultRunAnim, bool bHardLock)
{
	if (!pWeapon || !pWeapon->m_pPlayer)
		return false;

	// 不写 RunEnabled 或写 0 都不接管（必须先显式配 RunEnabled: 1 才启用）
	if (MCFG_Int(pszCfg, "RunEnabled", 0) <= 0)
		return false;

	// 开火动作正在播（硬锁）：蹲下、起跳也不能把它切掉，本帧整段吃掉。
	// 放在蹲/腾空分支之前，所以「一边按住移动一边蹲/跳」同样拦得住。
	if (bHardLock)
		return true;

	// 蹲下 / 腾空：不允许接 run。
	// 不看按键、直接看玩家自身的 FL_DUCKING / FL_ONGROUND，所以「按着移动键同时蹲或跳」也拦得住。
	// FL_DUCKING 要等蹲实了才置位，所以同时认 IN_DUCK 按键，按下那一帧就切待机。
	const bool bCrouch = FBitSet(pWeapon->m_pPlayer->pev->flags, FL_DUCKING)
		|| (pWeapon->m_pPlayer->pev->button & IN_DUCK) ? true : false;

	// 起跳那一帧 FL_ONGROUND 还在，补一个 IN_JUMP + 向上速度，跳起来立刻切待机
	const bool bAirborne = !FBitSet(pWeapon->m_pPlayer->pev->flags, FL_ONGROUND)
		|| (pWeapon->m_pPlayer->pev->button & IN_JUMP)
		|| pWeapon->m_pPlayer->pev->velocity.z > 60.0f ? true : false;

	if (bCrouch || bAirborne)
	{
		// 投掷流程里（已拉环/已松键还没扔出去）绝对不能吞 idle、也不能改 m_flTimeWeaponIdle：
		// 投出时机就是靠 m_flTimeWeaponIdle 计时的，被这里推后就会变成「拉环动作反复播」。
		// 这种情况只把 run 状态退回，然后把 idle 交还给上层去完成投掷。
		if (pWeapon->m_flStartThrow != invalid_time_point || pWeapon->m_flReleaseThrow != invalid_time_point)
		{
			if (pWeapon->pev->iuser2 == 2)
				pWeapon->pev->iuser2 = 1;
			return false;
		}

		const int iRunAnimNow = MCFG_Int(pszCfg, "RunIdleAnim", iDefaultRunAnim);

		// 只要当前不是「已经停在待机帧」，就立刻切待机。
		// 这样掏出（部署）动画播到一半按蹲/跳，也会当帧切掉，不会傻等部署播完。
		const bool bIdleNow = pWeapon->pev->iuser2 == 1
			&& pWeapon->m_pPlayer->pev->weaponanim == iIdleAnim;

		if (!bIdleNow)
		{
			pWeapon->SendWeaponAnim(iIdleAnim, pWeapon->UseDecrement() != FALSE);

			// 只有配置里真的写了 IdleTime（刀那套）才重置待机计时；
			// 投掷物没有这个字段，它的待机/投掷节奏由 wpn_grenade_throw.cpp 自己管，
			// 这里硬塞一个 20s 会把下一次 idle 顶掉，表现就是动作重播。
			const float flIdleTime = MCFG_Float(pszCfg, "IdleTime", -1.0f);
			if (flIdleTime > 0.0f)
				pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flIdleTime);

			// 部署被我们提前切掉了，部署门槛一起清掉，站起来/落地后能立刻接 run
			flNextRunIdle = gpGlobals->time;
		}
		(void)iRunAnimNow;

		pWeapon->pev->iuser2 = 1;	// 退回「非跑动」，落地/站起来后才能重新接 run
		return true;
	}

	// 动作动画还在播（开火 / 换弹 / 掏出 / 检视）：吃掉本次 idle，别让 run 插进去把这套动作顶掉。
	// 只看「计时没过 且 当前不是待机帧」——待机帧在等 IdleTime 时照样允许移动立刻切 run。
	// 禁用说明：这里原本靠 pev->weaponanim 判断「动作是否还在播」，但开火帧是客户端事件
	// EV_WeaponAnimation 直接改视图模型序列发的，服务端 pev->weaponanim 仍然停在待机编号，
	// 判断会误以为「已经在待机」而立刻放跑动帧，把开火动作切掉。
	// 现在统一改用 flNextRunIdle 这道「动作锁」：开火/换弹/检视/掏出都会把锁推到动作结束。

	// 动作锁没到期（掏出 / 开火 / 换弹 / 检视任一段动作在播）：吃掉本次 WeaponIdle，
	// 既不切 run、也不让原待机逻辑把这些动作顶掉。
	if (gpGlobals->time < flNextRunIdle)
		return true;

	// 正在投掷流程里不打断（普通武器这两个值恒为 invalid，判断不会命中）
	if (pWeapon->m_flStartThrow != invalid_time_point || pWeapon->m_flReleaseThrow != invalid_time_point)
		return false;

	// 和刀一样只认四个方向键（蹲/跳已经在上面拦掉了，不再算「在动」）
	const int iMoveButtons = IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT;
	const bool bMoving = (pWeapon->m_pPlayer->pev->button & iMoveButtons) != 0;
	const int iRunAnim = MCFG_Int(pszCfg, "RunIdleAnim", iDefaultRunAnim);
	// RunIdleTime 已废弃：固定 0，跑动帧发一次后完全交给模型 sequence 自己 loop
	const float flRepeat = 0.0f;

	if (bMoving)
	{
		// 静止 -> 跑动：跑动序列只发一次，之后靠模型 sequence 自己 loop。
		// 另外还要比对「当前动画是不是跑动帧」：换弹/开火结束时 iuser2 可能还是 2，
		// 但模型停在换弹尾帧，这时光看 iuser2 会以为已经发过，永远不补发 → 卡住不动。
		if (pWeapon->pev->iuser2 != 2 || pWeapon->m_pPlayer->pev->weaponanim != iRunAnim)
		{
			pWeapon->SendWeaponAnim(iRunAnim, pWeapon->UseDecrement() != FALSE);
			pWeapon->pev->iuser2 = 2;

			flNextRunIdle = gpGlobals->time;
			pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase();
			return true;
		}

		return true;
	}

	// 松键 -> 立刻回待机，并把待机计时重置成随机区间
	if (pWeapon->pev->iuser2 != 1)
	{
		pWeapon->pev->iuser2 = 1;
		pWeapon->SendWeaponAnim(iIdleAnim, pWeapon->UseDecrement() != FALSE);
		pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(RANDOM_FLOAT(
				MCFG_Float(pszCfg, "IdleMinTime", 10.0f),
				MCFG_Float(pszCfg, "IdleMaxTime", 15.0f)));
		return true;
	}

	return false;
}


void ResetWeaponRunIdle(CBasePlayerWeapon *pWeapon, time_point_t &flNextRunIdle, float flDeploySeconds)
{
	if (!pWeapon)
		return;

	pWeapon->pev->iuser2 = 1;

	if (flDeploySeconds > 0.0f)
		flNextRunIdle = gpGlobals->time + duration_t(flDeploySeconds);	// 部署期结束时刻
	else
		flNextRunIdle = gpGlobals->time;
}
}