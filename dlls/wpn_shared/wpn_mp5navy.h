#ifndef WPN_MP5NAVY_H
#define WPN_MP5NAVY_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//mp5navy
#define MP5NAVY_MAX_SPEED			250
#define MP5NAVY_DAMAGE			26
#define MP5NAVY_RANGE_MODIFER		0.84
#define MP5NAVY_RELOAD_TIME		2.63s
#define MP5NAVY_INSPECT_TIME		5.37s

class CMP5N : public CBasePlayerWeapon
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
	void MP5NAVYFire(float flSpread, duration_t flCycleTime, BOOL fUseAutoAim);

public:
	int m_iShell;
	int iShellOn;
	time_point_t m_flNextRunIdle;	// 跑动动作计时
	time_point_t m_flNextFireLock;	// 开火动作结束时刻：这段时间蹲/跳也不许打断
	bool m_bAttackHeld;		// 上一枪之后没松过扳机
	bool m_bStopFirePending;	// 连发打完、要补一帧 11 号收枪动作
	bool m_bStopAnimDone;		// 这一次按住期间已经补过 11 了

private:
	unsigned short m_usFireMP5N;
};

}

#endif
