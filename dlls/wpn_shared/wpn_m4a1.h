#ifndef WPN_M4A1_H
#define WPN_M4A1_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//m4a1
#define M4A1_MAX_SPEED		230
#define M4A1_DAMAGE		32
#define M4A1_DAMAGE_SIL		33
#define M4A1_RANGE_MODIFER      0.97
#define M4A1_RANGE_MODIFER_SIL  0.95
#define M4A1_RELOAD_TIME	3.05s
#define M4A1_INSPECT_TIME		4.85s

class CM4A1 : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	int GetItemInfo(ItemInfo *p) override;
	BOOL Deploy() override;
	float GetMaxSpeed() override;
	int iItemSlot() override { return PRIMARY_WEAPON_SLOT; }
	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void Inspect() override;	// 走公用检视（wpn_inspect.cpp），这里只补 run 锁
	void Reload() override;
	void WeaponIdle() override;
	BOOL UseDecrement() override {
#ifdef CLIENT_WEAPONS
		return TRUE;
#else
		return FALSE;
#endif
	}
	KnockbackData GetKnockBackData() override { return { 350.0f, 250.0f, 300.0f, 100.0f, 0.6f }; }

public:
	void M4A1Fire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim);

	int m_iShell;
	time_point_t m_flNextRunIdle;
	time_point_t m_flNextFireLock;	// 开火动作结束时刻：这段时间蹲/跳也不许打断	// 跑动动作计时（HandleWeaponRunIdle 用）
	bool m_bAttackHeld;		// 上一枪之后没松过扳机（true = 这一枪是长按连发）
	bool m_bStopFirePending;	// 连发打完、要补一帧 11 号收枪动作
	bool m_bStopAnimDone;		// 这一次按住期间已经补过 11 了，直到松手前不再重复
	int iShellOn;

private:
	unsigned short m_usFireM4A1;
};

}

#endif