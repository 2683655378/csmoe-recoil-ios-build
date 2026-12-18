#pragma once

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

class CBasePlayerWeapon;

// txt 驱动主武器（步枪 / 冲锋枪）公用：扫射帧组、收枪帧 11、跑动
// 逻辑与 M4A1 一致，状态放在 CBasePlayerWeapon 里，避免每把枪各写一份

// 开火开始时调用：维护连发状态，返回 true = 这一发属于扫射（客户端事件走 SweepAnim*）
bool WpnBeginShot(CBasePlayerWeapon *pWeapon, float flFireAnimTime);

// 弹匣打空的那一帧调用：该补 11 就发动作并返回 true（调用方直接 return）
bool WpnEmptyClipStop(CBasePlayerWeapon *pWeapon, const char *pszCfg);

// WeaponIdle 里调用：松手复位 + 收枪帧 11 + 跑动帧；返回 true = 本帧已处理
bool WpnIdleRun(CBasePlayerWeapon *pWeapon, const char *pszCfg, int iIdleAnim, int iDefaultRunAnim);

// 部署 / 换枪时重置跑动与开火状态
void WpnResetRun(CBasePlayerWeapon *pWeapon, float flSeconds);

}
