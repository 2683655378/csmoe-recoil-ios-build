#ifndef WPN_MELEE_RUN_H
#define WPN_MELEE_RUN_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

class CBasePlayerWeapon;

// ============================================================================
// 近战「移动 run 动作」处理（刀 / 僵尸刀共用）。
// 用法：
//   if (HandleMeleeRunIdle(this, s_pszCfg, KCFG_Int("IdleAnim", KNIFE_IDLE),
//           m_flNextRunIdle, KCFG_Int("RunIdleAnim", 2)))
//       return true;
//
// 和枪/投掷物的 wpn_run 的区别：
//   1) 抬手、挥砍冷却（m_flNextPrimaryAttack）没走完时整体让开，不把挥砍顶成跑动；
//   2) 待机计时固定用 txt 的 IdleTime，不用随机区间；
//   3) 不处理投掷物那套 m_flStartThrow/m_flReleaseThrow 流程。
// ============================================================================
bool HandleMeleeRunIdle(CBasePlayerWeapon *pWeapon, const char *pszCfg, int iIdleAnim,
		time_point_t &flNextRunIdle, int iDefaultRunAnim = 0);

// 复位 run 状态（iuser2 = 1 静止，并重置重发计时），放在 Deploy() 里。
// flDeploySeconds：掏出动画时长，这段时间 run 不接管、也不打断掏出。
void ResetMeleeRunIdle(CBasePlayerWeapon *pWeapon, time_point_t &flNextRunIdle, float flDeploySeconds = 0.0f);

}

#endif
