#ifndef WPN_GRENADE_ACTION_H
#define WPN_GRENADE_ACTION_H
#ifdef _WIN32
#pragma once
#endif

// ============================================================================
// 公用投掷物动作：大颗手雷（高爆/闪光/烟雾）共用同一套动作帧号与同一套
// Spawn / Precache / Deploy / 拉环 / 投掷 / 待机 / 检视 流程。
// 每颗手雷只提供自己的配置名、默认模型、默认音效、投掷实体类型与喊话文件，
// 具体的动作帧号、时长、抛物线（速度/重力/摩擦）全部从各自 txt 读。
// 本头文件必须在 namespace sv { / cl { 之后 include。
// ============================================================================

// 公用投掷物动作帧号（三颗手雷现在共用这一套序列）
enum grenade_shared_anim_e
{
	GRENADE_ANIM_IDLE	= 0,
	GRENADE_ANIM_PULLPIN = 1,
	GRENADE_ANIM_THROW	= 2,
	GRENADE_ANIM_DRAW	= 3
};

// 投掷实体类型（决定调用哪个 CGrenade 生成函数）
enum grenade_throw_kind_e
{
	GRENADE_THROW_HE	= 0,	// CGrenade::ShootTimed2
	GRENADE_THROW_FLASH = 1,	// CGrenade::ShootTimed
	GRENADE_THROW_SMOKE = 2		// CGrenade::ShootSmokeGrenade
};

// 投掷物配置：只留“身份”字段（配置名 / 武器 ID / 投掷类型 / 喊话），
// 模型、弹药、槽位、数量、引信、音效、事件全部只从各自 txt 读，cpp 不给默认值
struct GrenadeActCfg
{
	const char *pszCfg;			// scripts/weapon_xxx.txt
	int iId;					// WEAPON_HEGRENADE ...
	int iThrowKind;				// grenade_throw_kind_e
	bool bHasEvent;				// true = 这次有事件帧号要写回 pusEvent
	unsigned short *pusEvent;	// 事件槽（bHasEvent 为 true 时写）
	const char *pszShoutGR;		// 喊话文件，nullptr = 这一方不喊话
	const char *pszShoutBL;
};

// 公用动作帧号读取（txt 可改，默认就是公用序列）
inline int GrenadeAct_Anim(const GrenadeActCfg &c, const char *pszKey)
{
	return MCFG_Int(c.pszCfg, pszKey, 0);	// 帧号只认 txt
}

inline void GrenadeAct_Spawn(CBasePlayerWeapon *pW, const GrenadeActCfg &c)
{
	pW->Precache();
	pW->m_iId = (WeaponIdType)c.iId;

	SET_MODEL(ENT(pW->pev), (char *)MCFG_Path(MCFG_Str(c.pszCfg, "WModel", "")));

	pW->pev->dmg = 4;

	// 携带数量只认 txt 的 Amount，没写就是 0（不给）
	int iAmount = MCFG_Int(c.pszCfg, "Amount", 0);
	pW->m_iDefaultAmmo = iAmount;

	pW->m_flStartThrow = invalid_time_point;
	pW->m_flReleaseThrow = invalid_time_point;

	pW->FallInit();
}

inline void GrenadeAct_Precache(CBasePlayerWeapon *pW, const GrenadeActCfg &c)
{
	PRECACHE_MODEL((char *)MCFG_Path(MCFG_Str(c.pszCfg, "VModel", "")));

	// 手里的 P 模型也要预缓存：DefaultDeploy 会把它设成武器实体模型（别人看到的那把），
	// 不预缓存的话换成 txt 里的自定义 P 模型后，其他玩家那边会直接看不到
	PRECACHE_MODEL((char *)MCFG_Path(MCFG_Str(c.pszCfg, "PModel", "")));

	// 飞行轨迹用的 spr 走各自 txt（与 ggrenade.cpp 的 StartTrailConfigured 同一键）
	// txt 没写的路径一律跳过，避免 precache 空串
	auto PrecacheSpr = [&c](const char *pszKey) {
		const char *psz = MCFG_Str(c.pszCfg, pszKey, "");
		if (psz && psz[0])
			PRECACHE_MODEL((char *)MCFG_Path(psz));
	};
	PrecacheSpr("TrailSpr");
	PrecacheSpr("ExploSpr1");
	PrecacheSpr("ExploSpr2");
	PrecacheSpr("SmokeSpr");
	PrecacheSpr("SmokeCloudSpr");

	// 真正会被播放的音效只有这两类：爆炸 ExploSnd、弹跳 BounceSnd，逐条预缓存
	{
		const char *pszSnd = MCFG_Str(c.pszCfg, "ExploSnd", "");
		if (pszSnd && pszSnd[0])
			PRECACHE_SOUND((char *)MCFG_Path(pszSnd));
		pszSnd = MCFG_Str(c.pszCfg, "BounceSnd", "");
		if (pszSnd && pszSnd[0])
			PRECACHE_SOUND((char *)MCFG_Path(pszSnd));
	}

	if (c.bHasEvent && c.pusEvent)
	{
		const char *pszEv = MCFG_Str(c.pszCfg, "EventFile", "");
		if (pszEv && pszEv[0])
			*c.pusEvent = PRECACHE_EVENT(1, (char *)pszEv);
	}
}

inline int GrenadeAct_GetItemInfo(CBasePlayerWeapon *pW, const GrenadeActCfg &c, ItemInfo *p)
{
	p->pszName = STRING(pW->pev->classname);
	p->pszAmmo1 = (char *)MCFG_Str(c.pszCfg, "AmmoType", "");	// 弹药类型走 txt 的 AmmoType

	int iMaxAmmo = MCFG_Int(c.pszCfg, "MaxAmmo", 0);
	p->iMaxAmmo1 = iMaxAmmo;
	p->pszAmmo2 = NULL;
	p->iMaxAmmo2 = -1;
	p->iMaxClip = WEAPON_NOCLIP;
	p->iSlot = MCFG_Int(c.pszCfg, "Slot", 0);
	p->iPosition = MCFG_Int(c.pszCfg, "Position", 0);
	p->iId = pW->m_iId = (WeaponIdType)c.iId;

	int iWeight = MCFG_Int(c.pszCfg, "Weight", 0);
	p->iWeight = iWeight;
	p->iFlags = ITEM_FLAG_LIMITINWORLD | ITEM_FLAG_EXHAUSTIBLE;

	return 1;
}

inline BOOL GrenadeAct_Deploy(CBasePlayerWeapon *pW, const GrenadeActCfg &c, bool bEnabled, time_point_t &flNextRunIdle)
{
	// 缺 txt：不许掏出来（跟主武器同一个规矩）
	if (!bEnabled)
		return FALSE;

	pW->m_flReleaseThrow = invalid_time_point;
	// 持投掷物时的移速：txt 的 WalkSpeed，没写就是原版 250
	{
		pW->m_fMaxSpeed = MCFG_Float(c.pszCfg, "WalkSpeed", 0.0f);	// 只认 txt
	}

	const int iDrawAnim = GrenadeAct_Anim(c, "DrawAnim");
	const float flDrawTime = MCFG_Float(c.pszCfg, "DrawAnimTime", 0.0f);

	// 抬枪期间不接 run、不能开火（时长走 txt）
	ResetWeaponRunIdle(pW, flNextRunIdle, flDrawTime);

	BOOL bDeployed = pW->DefaultDeploy((char *)MCFG_Path(MCFG_Str(c.pszCfg, "VModel", "")),
			(char *)MCFG_Path(MCFG_Str(c.pszCfg, "PModel", "")), iDrawAnim, "grenade", pW->UseDecrement() != FALSE);

	pW->m_pPlayer->m_flNextAttack = duration_t(flDrawTime);
	pW->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	pW->m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(flDrawTime);
	flNextRunIdle = gpGlobals->time + duration_t(flDrawTime);

	return bDeployed;
}

inline BOOL GrenadeAct_CanDeploy(CBasePlayerWeapon *pW, bool bEnabled)
{
	// 缺 txt：切不过去
	if (!bEnabled)
		return FALSE;

	return pW->m_pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType] != 0;
}

inline void GrenadeAct_Holster(CBasePlayerWeapon *pW, const GrenadeActCfg &c)
{
	pW->m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + duration_t(MCFG_Float(c.pszCfg, "HolsterTime", 0.0f));

	if (!pW->m_pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType])
	{
		pW->m_pPlayer->pev->weapons &= ~(1 << c.iId);
		pW->DestroyItem();
	}

	pW->m_flStartThrow = invalid_time_point;
	pW->m_flReleaseThrow = invalid_time_point;
}

inline void GrenadeAct_PrimaryAttack(CBasePlayerWeapon *pW, const GrenadeActCfg &c, bool bEnabled)
{
	// 缺 txt：不能扔
	if (!bEnabled)
		return;

	if (pW->m_flStartThrow == invalid_time_point && pW->m_pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType] > 0)
	{
		pW->m_flStartThrow = gpGlobals->time;
		pW->m_flReleaseThrow = invalid_time_point;
		pW->SendWeaponAnim(GrenadeAct_Anim(c, "PullPinAnim"), pW->UseDecrement() != FALSE);
		pW->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(MCFG_Float(c.pszCfg, "PullPinTime", 0.0f));
	}
}

inline void GrenadeAct_WeaponIdle(CBasePlayerWeapon *pW, const GrenadeActCfg &c, bool bEnabled, time_point_t &flNextRunIdle)
{
	CBasePlayer *pPlayer = pW->m_pPlayer;

	if (pW->m_flReleaseThrow == invalid_time_point && pW->m_flStartThrow != invalid_time_point)
		pW->m_flReleaseThrow = gpGlobals->time;

	// 跑动动作：投掷流程中（已拉环/已松键）一律不接，避免把投出时机吞掉
	if (pW->m_flStartThrow == invalid_time_point && pW->m_flReleaseThrow == invalid_time_point)
	{
		if (HandleWeaponRunIdle(pW, c.pszCfg, GrenadeAct_Anim(c, "IdleAnim"),
				flNextRunIdle, MCFG_Int(c.pszCfg, "RunIdleAnim", 0)))
			return;
	}

	if (pW->m_flTimeWeaponIdle > UTIL_WeaponTimeBase())
		return;

	if (pW->m_flStartThrow != invalid_time_point)
	{
#ifndef CLIENT_DLL
		// 角色投掷物喊话：按性别/阵营播 CF 语音包（见 wpn_grenvoice.h），
		// 1.6 的 !MRAD_FIREINHOLE sentence 只在语音包缺失时兜底
		if (c.pszShoutGR || c.pszShoutBL)
			GrenadeShoutFireInTheHole(pPlayer, c.pszShoutGR, c.pszShoutBL);
#endif
		// 抛物线：投掷角与初速（初速系数/上限走 txt）
		Vector angThrow = pPlayer->pev->v_angle + pPlayer->pev->punchangle;

		if (angThrow.x < 0)
			angThrow.x = -10 + angThrow.x * ((90 - 10) / 90.0);
		else
			angThrow.x = -10 + angThrow.x * ((90 + 10) / 90.0);

		float flSpeedCoef = MCFG_Float(c.pszCfg, "ThrowSpeed", 0.0f);
		float flSpeedMax = MCFG_Float(c.pszCfg, "MaxThrowSpeed", 0.0f);

		float flVel = (90 - angThrow.x) * flSpeedCoef;

		if (flVel > flSpeedMax)
			flVel = flSpeedMax;

		UTIL_MakeVectors(angThrow);
		Vector vecSrc = pPlayer->pev->origin + pPlayer->pev->view_ofs + gpGlobals->v_forward * 16;
		Vector vecThrow = gpGlobals->v_forward * flVel + pPlayer->pev->velocity;

		float flFuse = MCFG_Float(c.pszCfg, "FuseTime", 0.0f);
		duration_t time = duration_t(flFuse);

		switch (c.iThrowKind)
		{
		case GRENADE_THROW_HE:
			CGrenade::ShootTimed2(pPlayer->pev, vecSrc, vecThrow, time, pPlayer->m_iTeam, c.pusEvent ? *c.pusEvent : 0);
			break;
		case GRENADE_THROW_FLASH:
			CGrenade::ShootTimed(pPlayer->pev, vecSrc, vecThrow, time);
			break;
		case GRENADE_THROW_SMOKE:
		default:
			CGrenade::ShootSmokeGrenade(pPlayer->pev, vecSrc, vecThrow, time, c.pusEvent ? *c.pusEvent : 0);
			break;
		}

		pW->SendWeaponAnim(GrenadeAct_Anim(c, "ThrowAnim"), pW->UseDecrement() != FALSE);

#ifndef CLIENT_DLL
		pPlayer->SetAnimation(PLAYER_ATTACK1);
#endif
		pW->m_flStartThrow = invalid_time_point;

		const float flCycle = MCFG_Float(c.pszCfg, "ThrowCycle", 0.0f);
		pW->m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(flCycle);
		pW->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(MCFG_Float(c.pszCfg, "ThrowAnimTime", 0.0f));
		pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType]--;

		if (!pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType])
			pW->m_flTimeWeaponIdle = pW->m_flNextSecondaryAttack = pW->m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + duration_t(flCycle);

		return;
	}
	else if (pW->m_flReleaseThrow != invalid_time_point)
	{
		// 松键回到待机：还有弹就重新掏出来，没了就收枪
		pW->m_flStartThrow = invalid_time_point;

		if (pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType])
		{
			pW->SendWeaponAnim(GrenadeAct_Anim(c, "DrawAnim"), pW->UseDecrement() != FALSE);
			pW->m_flReleaseThrow = invalid_time_point;
			pW->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(RANDOM_FLOAT(MCFG_Float(c.pszCfg, "IdleMinTime", 0.0f), MCFG_Float(c.pszCfg, "IdleMaxTime", 0.0f)));
		}
		else
			pW->RetireWeapon();

		return;
	}

	if (pPlayer->m_rgAmmo[pW->m_iPrimaryAmmoType])
	{
		pW->SendWeaponAnim(GrenadeAct_Anim(c, "IdleAnim"), pW->UseDecrement() != FALSE);
		pW->m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + duration_t(RANDOM_FLOAT(MCFG_Float(c.pszCfg, "IdleMinTime", 0.0f), MCFG_Float(c.pszCfg, "IdleMaxTime", 0.0f)));
	}
}

inline void GrenadeAct_Inspect(CBasePlayerWeapon *pW, time_point_t &flNextRunIdle)
{
#ifndef CLIENT_DLL
	// 正在投掷流程中不检视（公用实现里也有守卫，这里再挡一层）
	if (pW->m_flStartThrow != invalid_time_point || pW->m_flReleaseThrow != invalid_time_point)
		return;

	const time_point_t flBefore = pW->m_flNextCfgInspect;

	pW->CBasePlayerWeapon::Inspect();	// 走公用检视（wpn_inspect.cpp）

	// 真播了检视才补 run 锁：检视期间不许跑动/待机抢帧
	if (pW->m_flNextCfgInspect > flBefore)
		flNextRunIdle = pW->m_flNextCfgInspect;
#endif
}

#endif // WPN_GRENADE_ACTION_H
