#ifndef WPN_RUN_H
#define WPN_RUN_H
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
// 通用「移动 run 动作」处理：任意武器只要在 WeaponIdle() 开头调用一次，
// 就能用自己 txt 里的 RunEnabled / RunIdleAnim 两项驱动（RunIdleTime 已废弃，恒为 0）。
//
// 用法（示例：闪光弹）：
//   if (HandleWeaponRunIdle(this, "weapon_flashbang", FLASHBANG_IDLE, m_flNextRunIdle))
//       return;
//
//   pWeapon         : 当前武器（this）
//   pszCfg          : 读哪份 scripts/<name>.txt（文件名 = 配置名，如 "weapon_ak47"）
//   iIdleAnim       : 松键后回到待机播放的帧号（一般就是该武器的 IDLE 枚举）
//   flNextRunIdle   : 武器类里的时间成员，由本函数写入
//   iDefaultRunAnim : txt 没写 RunIdleAnim 时的默认跑动帧（默认 0，跑动帧一律以 txt 的 RunIdleAnim 为准）
//
// 返回值：true = 本次 idle 已被接管，调用方直接 return；false = 交给原 idle 逻辑。
// 另外会顺带在 txt 里读 IdleMinTime / IdleMaxTime（默认 10 / 15）决定松键待机时长。
// ============================================================================
// bHardLock = true：开火动作正在播，蹲下/起跳也不许打断，整帧吃掉
bool HandleWeaponRunIdle(CBasePlayerWeapon *pWeapon, const char *pszCfg, int iIdleAnim,
		time_point_t &flNextRunIdle, int iDefaultRunAnim = 0, bool bHardLock = false);

// 复位 run 状态（iuser2 = 1 静止，并重置重发计时）。
// 必须放在 Deploy() 里：切枪回来时玩家可能还在移动，不复位就会停留在「跑动」态，
// 导致看不到 run 帧，必须松开按键再按才触发。
//
// flDeploySeconds：部署（掏出）动画时长。这段时间里 run 不接管、也不打断掏出动作；
// 等部署播完后，才按当时的移动状态决定「继续 run」还是「回到待机」。
void ResetWeaponRunIdle(CBasePlayerWeapon *pWeapon, time_point_t &flNextRunIdle, float flDeploySeconds = 0.0f);

}

#endif
