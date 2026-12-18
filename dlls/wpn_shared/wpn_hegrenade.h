#ifndef WPN_HEGRENADE_H
#define WPN_HEGRENADE_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//hegrenade
#define HEGRENADE_MAX_SPEED		250

class CHEGrenade : public CBasePlayerWeapon
{
public:
	virtual void Spawn();
	virtual void Precache();
	virtual int GetItemInfo(ItemInfo *p);
	virtual BOOL CanDeploy();
	virtual BOOL CanDrop() { return FALSE; }
	virtual BOOL CanHolster();
	virtual BOOL Deploy();
	virtual void Holster(int skiplocal);
	virtual float GetMaxSpeed() { return m_fMaxSpeed; }
	virtual int iItemSlot() { return GRENADE_SLOT; }
	virtual void PrimaryAttack();
	virtual void SecondaryAttack();
	void Inspect() override;	// 走公用检视（wpn_inspect.cpp），这里只补 run 锁
	virtual void WeaponIdle();
	virtual BOOL UseDecrement()
	{
#ifdef CLIENT_WEAPONS
		return TRUE;
#else
		return FALSE;
#endif
	}

public:

public:
	time_point_t m_flNextRunIdle;	// 跑动动作计时
	unsigned short m_usCreateExplosion;
};

}

#endif