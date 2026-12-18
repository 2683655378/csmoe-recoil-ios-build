#ifndef MELEE_SHARED_H
#define MELEE_SHARED_H

// 近战武器公用命中音处理：
// 一把近战只用一个命中音，键名固定为下面这一个常量，不再提供 HitSound1~4 随机挑选。
// 路径写在各自 txt 的 HitSound 里（留空 = 不发声）；后续新增近战直接复用这三个函数。

#define MELEE_HITSOUND_KEY	"HitSound"

inline const char *MeleeHitSoundPath(const char *pszCfg)
{
	return MCFG_Str(pszCfg, MELEE_HITSOUND_KEY, "");
}

inline void MeleePrecacheHitSound(const char *pszCfg)
{
	const char *pszPath = MeleeHitSoundPath(pszCfg);

	if (pszPath && pszPath[0])
		PRECACHE_SOUND((char *)pszPath);
}

inline void MeleePlayHitSound(edict_t *pEdict, const char *pszCfg)
{
	const char *pszPath = MeleeHitSoundPath(pszCfg);

	if (!pszPath || !pszPath[0])
		return;

	EMIT_SOUND(pEdict, CHAN_WEAPON, (char *)pszPath,
		MCFG_Float(pszCfg, "HitSoundVolume", VOL_NORM), ATTN_NORM);
}

#endif // MELEE_SHARED_H
