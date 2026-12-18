#ifndef WPN_C4_H
#define WPN_C4_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//C4
#define C4_MAX_AMMO		1
#define C4_MAX_SPEED		250.0
#define C4_ARMING_ON_TIME	3.0	// 默认安放时长，可用 scripts/weapon_c4.txt 的 ArmTime 覆盖

class CC4 : public CBasePlayerWeapon
{
public:
	virtual void Spawn();
	virtual void Precache();
	virtual void KeyValue(KeyValueData *pkvd);
	virtual void Use(CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value);
	virtual int GetItemInfo(ItemInfo *p);
	virtual BOOL Deploy();
	virtual void Holster(int skiplocal);
	virtual float GetMaxSpeed();
	virtual int iItemSlot() { return C4_SLOT; }
	virtual void PrimaryAttack();
	virtual void WeaponIdle();
	void Inspect() override;	// 走公用检视（wpn_inspect.cpp），配置名 = weapon_c4
	bool InspectNeedsAmmo() override { return false; }	// C4 不靠弹药，没弹药也要能检视
	virtual BOOL UseDecrement()
	{
#ifdef CLIENT_WEAPONS
		return TRUE;
#else
		return FALSE;
#endif
	}

public:
	bool m_bStartedArming;
	bool m_bBombPlacedAnimation;
	time_point_t m_fArmedTime;
	time_point_t m_flNextRunIdle;	// 跑动动作计时（HandleWeaponRunIdle 用）

private:
	bool m_bHasShield;
};

}

#endif