#ifndef WPN_KNIFE_H
#define WPN_KNIFE_H
#ifdef _WIN32
#pragma once
#endif

#ifdef CLIENT_DLL
namespace cl {
#else
namespace sv {
#endif

//knife
#define KNIFE_BODYHIT_VOLUME		128
#define KNIFE_WALLHIT_VOLUME		512
#define KNIFE_MAX_SPEED			250
#define KNIFE_MAX_SPEED_SHIELD		180
#define KNIFE_INSPECT_TIME		4.92s

class CKnife : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	int GetItemInfo(ItemInfo *p) override;
	BOOL CanDrop() override { return FALSE; }
	BOOL Deploy() override;
	void Holster(int skiplocal) override;
	float GetMaxSpeed() override { return m_fMaxSpeed; }
	int iItemSlot() override { return KNIFE_SLOT; }
	void PrimaryAttack() override;
	void ChangeModel() override;
	void SecondaryAttack() override;
	BOOL UseDecrement() override {
#ifdef CLIENT_WEAPONS
		return TRUE;
#else
		return FALSE;
#endif
	}
	void WeaponIdle() override;

public:
	void EXPORT SwingAgain();

	// 命中窗口（服务端）：出手后延迟 D 秒开始，窗内逐帧扫，命中即结算
	void StartMeleeWindow(int iKind, float flDamage, float flDelay, float flWindow);
	void EXPORT MeleeWindowThink(void);
	void EXPORT Smack();

	NOXREF void WeaponAnimation(int iAnimation);
	int Stab(int fFirst);
	int Swing(int fFirst);

public:
	bool ShieldSecondaryFire(int iUpAnim, int iDownAnim);
	void SetPlayerShieldAnim();
	void ResetPlayerShieldAnim();

public:
	static const char *s_pszCfg;	// txt 配置文件名（weapon_knife）

public:
	TraceResult m_trHit;
	Vector m_vecHitSrc;	// 刀痕材质判定用的命中起点
	unsigned short m_usKnife;
	int m_SeqModel;
	bool m_bHeldAttack;	// 上一次挥砍开始时左键是否仍按住（长按判定）
	bool m_bSwingChain;	// 本次是否为长按接续（true 才交叉下一套动作）
	time_point_t m_flNextRunIdle;	// run 重发/部署结束计时（HandleWeaponRunIdle 用）

	// 命中窗口：出手 → 等 HitDelay 秒 → 在 HitWindow 内逐帧扫，命中即结算
	bool m_bMeleeWindow;			// 窗口是否还在跑
	time_point_t m_flMeleeWindowStart;	// 开始判定时刻
	time_point_t m_flMeleeWindowEnd;	// 窗口截止时刻
	int m_iMeleeWindowKind;			// 0 = 挥砍，1 = 刺击
	float m_flMeleeWindowDamage;		// 已乘好连击/生化倍率的基础伤害（背刺在命中帧再乘）
};

void FindHullIntersection(const Vector &vecSrc, TraceResult &tr, const float *mins, const float *maxs, edict_t *pEntity);

}

#endif