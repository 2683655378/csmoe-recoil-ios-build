#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "wpn_txtfire.h"
#include "wpn_run.h"
#include "../moe_cfg.h"

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

bool WpnBeginShot(CBasePlayerWeapon *pWeapon, float flFireAnimTime)
{
	if (!pWeapon)
		return false;

	// 上一枪之后扳机一直没松 → 这一发属于扫射（8/9/10 那组）
	const bool bSweep = pWeapon->m_bTxtAttackHeld;

	if (bSweep)
		pWeapon->m_bTxtStopPending = true;	// 扫射过的这一轮，结束要补 11

	pWeapon->m_bTxtAttackHeld = true;

	// 开火动作整段硬锁：期间蹲/跳/跑动都不许打断
	pWeapon->m_flTxtFireLock = gpGlobals->time + duration_t(flFireAnimTime);
	pWeapon->m_flTxtNextRunIdle = pWeapon->m_flTxtFireLock;

	return bSweep;
}

bool WpnEmptyClipStop(CBasePlayerWeapon *pWeapon, const char *pszCfg)
{
	if (!pWeapon || !pWeapon->m_pPlayer)
		return false;

	if (!pWeapon->m_bTxtStopPending || pWeapon->m_bTxtStopDone)
		return false;

	// 打空但还有备弹：下一帧就直接进换弹，这里不要先播 11 收枪帧
	// （否则按住打完最后一发会闪一次 11，再被换弹动作顶掉）
	if (pWeapon->m_iPrimaryAmmoType >= 0
			&& pWeapon->m_pPlayer->m_rgAmmo[pWeapon->m_iPrimaryAmmoType] > 0)
	{
		pWeapon->m_bTxtStopPending = false;
		pWeapon->m_bTxtAttackHeld = false;
		return false;
	}

	float flStop = MCFG_Float(pszCfg, "StopAnimTime", 0.35f);

	if (flStop <= 0.0f)
		flStop = 0.35f;

	pWeapon->SendWeaponAnim(MCFG_Int(pszCfg, "StopAnim", 11), pWeapon->UseDecrement() != FALSE);

	pWeapon->m_bTxtStopPending = false;
	pWeapon->m_bTxtAttackHeld = false;
	pWeapon->m_bTxtStopDone = true;
	pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStop);
	pWeapon->m_flTxtNextRunIdle = gpGlobals->time + duration_t(flStop);
	pWeapon->m_flNextPrimaryAttack = pWeapon->m_flNextSecondaryAttack =
		UTIL_WeaponTimeBase() + duration_t(flStop);

	return true;
}

bool WpnIdleRun(CBasePlayerWeapon *pWeapon, const char *pszCfg, int iIdleAnim, int iDefaultRunAnim)
{
	if (!pWeapon || !pWeapon->m_pPlayer)
		return false;

	const bool bAttackDown = (pWeapon->m_pPlayer->pev->button & IN_ATTACK) != 0;

	// 松手了：连发状态结束，下一次按住可以重新补收枪帧
	if (!bAttackDown)
	{
		pWeapon->m_bTxtAttackHeld = false;
		pWeapon->m_bTxtStopDone = false;
	}

	// 弹匣、备弹都空：不补 11（空枪点一下不该出收枪帧）
	if (pWeapon->m_iClip <= 0 && pWeapon->m_iPrimaryAmmoType >= 0
			&& pWeapon->m_pPlayer->m_rgAmmo[pWeapon->m_iPrimaryAmmoType] <= 0)
	{
		pWeapon->m_bTxtStopPending = false;
	}

	// 持续开火结束：从扫射帧组切到 11 号收枪，同一次按住只补一次
	if (pWeapon->m_bTxtStopPending && !pWeapon->m_bTxtStopDone && !bAttackDown)
	{
		float flStop = MCFG_Float(pszCfg, "StopAnimTime", 0.35f);

		if (flStop <= 0.0f)
			flStop = 0.35f;

		pWeapon->SendWeaponAnim(MCFG_Int(pszCfg, "StopAnim", 11), pWeapon->UseDecrement() != FALSE);

		pWeapon->m_bTxtStopPending = false;
		pWeapon->m_bTxtStopDone = true;
		pWeapon->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flStop);
		pWeapon->m_flTxtNextRunIdle = gpGlobals->time + duration_t(flStop);
		return true;
	}

	// 跑动帧：开火动作还没播完时整帧吃掉（蹲/跳也不许打断）
	const bool bHardLock = gpGlobals->time < pWeapon->m_flTxtFireLock;

	return HandleWeaponRunIdle(pWeapon, pszCfg, iIdleAnim, pWeapon->m_flTxtNextRunIdle,
			iDefaultRunAnim, bHardLock ? true : false);
}

void WpnResetRun(CBasePlayerWeapon *pWeapon, float flSeconds)
{
	if (!pWeapon)
		return;

	pWeapon->m_bTxtAttackHeld = false;
	pWeapon->m_bTxtStopPending = false;
	pWeapon->m_bTxtStopDone = false;
	pWeapon->m_flTxtFireLock = gpGlobals->time;

	ResetWeaponRunIdle(pWeapon, pWeapon->m_flTxtNextRunIdle, flSeconds);
}

}
