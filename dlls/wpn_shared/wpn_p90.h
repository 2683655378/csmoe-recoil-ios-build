#ifndef WPN_P90_H
#define WPN_P90_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//p90
#define P90_MAX_SPEED			245
#define P90_DAMAGE			21
#define P90_RANGE_MODIFER		0.885
#define P90_RELOAD_TIME		3.4s
#define P90_INSPECT_TIME		4.24s

class CP90 : public CBasePlayerWeapon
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
	void Inspect() override;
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
	void P90Fire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim);

public:
	int m_iShell;
	int iShellOn;
	time_point_t m_flNextRunIdle;	// 跑动动作计时
	time_point_t m_flNextFireLock;	// 开火动作结束时刻：这段时间蹲/跳也不许打断
	bool m_bAttackHeld;		// 上一枪之后没松过扳机
	bool m_bStopFirePending;	// 连发打完、要补一帧 11 号收枪动作
	bool m_bStopAnimDone;		// 这一次按住期间已经补过 11 了

private:
	unsigned short m_usFireP90;
};

}

#endif
