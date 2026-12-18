#ifndef WPN_DEAGLE_H
#define WPN_DEAGLE_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

// Desert Eagle：整把走 scripts/weapon_deagle.txt，键名和 M4A1 / MP5 那套一致
#define DEAGLE_MAX_SPEED	250
#define DEAGLE_DAMAGE		56
#define DEAGLE_RANGE_MODIFER	0.81
#define DEAGLE_RELOAD_TIME	2.2s
#define DEAGLE_INSPECT_TIME	5.7s

class CDEAGLE : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	int GetItemInfo(ItemInfo *p) override;
	BOOL Deploy() override;
	float GetMaxSpeed() override;
	int iItemSlot() override { return PISTOL_SLOT; }
	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void Reload() override;
	void Inspect() override;
	duration_t GetInspectTime() override { return duration_t(m_flCfgInspectTime > 0.0f ? m_flCfgInspectTime : 5.7f); }
	void WeaponIdle() override;
	BOOL UseDecrement() override {
#ifdef CLIENT_WEAPONS
		return TRUE;
#else
		return FALSE;
#endif
	}
	BOOL IsPistol() override { return TRUE; }
	KnockbackData GetKnockBackData() override { return { 350.0f, 250.0f, 350.0f, 100.0f, 0.6f }; }

public:
	void DEAGLEFire(float flSpread, duration_t flCycleTime, BOOL fUseSemi);
	float GetDamage() const;

public:
	int m_iShell;
	time_point_t m_flNextRunIdle;	// 跑动动作计时
	time_point_t m_flNextFireLock;	// 开火动作结束时刻：这段时间蹲/跳也不许打断

private:
	unsigned short m_usFireDeagle;
};

}

#endif
