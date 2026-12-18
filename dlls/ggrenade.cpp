
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "nodes.h"
#include "soundent.h"
#include "decals.h"
#include "player.h"
#include "gamerules.h"
#include "hltv.h"
#include "game.h"
#include "globals.h"

#include "bot_include.h"
#include "moe_cfg.h"
#include "gamemode/mods.h"

#define GREN_Str(c, k, d)		MCFG_Str(c, k, d)
#define GREN_Float(c, k, d)	MCFG_Float(c, k, d)

namespace sv {

/* effect sprite from txt: sprite path is read from the owning weapon cfg, index is cached by PRECACHE_MODEL */
static int GrenEffectSpr(const char *pszCfg, const char *pszKey, const char *pszDef)
{
	const char *pszSpr = GREN_Str(pszCfg, pszKey, pszDef);
	return PRECACHE_MODEL((char *)MCFG_Path(pszSpr));
}



/*
* Globals initialization
*/
TYPEDESCRIPTION CGrenade::m_SaveData[] =
{
	DEFINE_FIELD(CGrenade, m_fAttenu, FIELD_FLOAT),
	DEFINE_FIELD(CGrenade, m_flNextFreq, FIELD_TIME),
	DEFINE_FIELD(CGrenade, m_flC4Blow, FIELD_TIME),
	DEFINE_FIELD(CGrenade, m_flNextFreqInterval, FIELD_TIME),
	DEFINE_FIELD(CGrenade, m_flNextBeep, FIELD_TIME),
	DEFINE_FIELD(CGrenade, m_flDefuseCountDown, FIELD_TIME),
	DEFINE_FIELD(CGrenade, m_flNextBlink, FIELD_TIME),
	DEFINE_FIELD(CGrenade, m_pentCurBombTarget, FIELD_EDICT),
	DEFINE_FIELD(CGrenade, m_sBeepName, FIELD_POINTER),
	DEFINE_FIELD(CGrenade, m_bIsC4, FIELD_BOOLEAN),
	DEFINE_FIELD(CGrenade, m_bStartDefuse, FIELD_BOOLEAN),
	DEFINE_FIELD(CGrenade, m_SGSmoke, FIELD_INTEGER),
	DEFINE_FIELD(CGrenade, m_bJustBlew, FIELD_BOOLEAN),
	DEFINE_FIELD(CGrenade, m_bLightSmoke, FIELD_BOOLEAN),
	DEFINE_FIELD(CGrenade, m_usEvent, FIELD_INTEGER),
	DEFINE_FIELD(CGrenade, m_flLastBounceSnd, FIELD_TIME),
};

LINK_ENTITY_TO_CLASS(grenade, CGrenade);

void CGrenade::Explode(Vector vecSrc, Vector vecAim)
{
	TraceResult tr;
	UTIL_TraceLine(pev->origin, pev->origin + Vector(0, 0, -32), ignore_monsters, ENT(pev), &tr);
	Explode(&tr, DMG_BLAST);
}

// UNDONE: temporary scorching for PreAlpha - find a less sleazy permenant solution.

void CGrenade::Explode(TraceResult *pTrace, int bitsDamageType)
{
	float flRndSound; // sound randomizer

	pev->model = iStringNull; // invisible
	pev->solid = SOLID_NOT; // intangible
	pev->takedamage = DAMAGE_NO;

	// Pull out of the wall a bit
	if (pTrace->flFraction != 1.0f)
	{
		pev->origin = pTrace->vecEndPos + (pTrace->vecPlaneNormal * (pev->dmg - 24.0f) * 0.6f);
	}

	int iContents = UTIL_PointContents(pev->origin);
	CSoundEnt::InsertSound(bits_SOUND_COMBAT, pev->origin, NORMAL_EXPLOSION_VOLUME, 3s);

	entvars_t *pevOwner;
	if (pev->owner)
		pevOwner = VARS(pev->owner);
	else
		pevOwner = NULL;

	if (TheBots != NULL)
	{
		TheBots->OnEvent(EVENT_FLASHBANG_GRENADE_EXPLODED, CBaseEntity::Instance(pev->owner), (CBaseEntity *)&pev->origin);
	}

	// can't traceline attack owner if this is set
	pev->owner = NULL;

	RadiusFlash(pev->origin, pev, pevOwner, 4);

	if (RANDOM_FLOAT(0, 1) < 0.5f)
		UTIL_DecalTrace(pTrace, DECAL_SCORCH1);
	else
		UTIL_DecalTrace(pTrace, DECAL_SCORCH2);

	// TODO: unused
	flRndSound = RANDOM_FLOAT(0, 1);

	/* single flashbang blast sound from scripts/weapon_flashbang.txt */
	EMIT_SOUND(ENT(pev), CHAN_VOICE, GREN_Str("weapon_flashbang", "ExploSnd", "weapons/flashbang-1.wav"), GREN_Float("weapon_flashbang", "ExploVol", 0.55f), ATTN_NORM);

	pev->effects |= EF_NODRAW;
	SetThink(&CGrenade::Smoke);
	pev->velocity = g_vecZero;
	pev->nextthink = gpGlobals->time + 0.3s;

	if (iContents != CONTENTS_WATER)
	{
		int sparkCount = RANDOM_LONG(0, 3);

		for (int i = 0; i < sparkCount; ++i)
			Create("spark_shower", pev->origin, pTrace->vecPlaneNormal, NULL);
	}
}

void CGrenade::Explode2(TraceResult *pTrace, int bitsDamageType)
{
	float flRndSound; // sound randomizer
	CHalfLifeMultiplay *mp = g_pGameRules;

	pev->model = iStringNull; // invisible
	pev->solid = SOLID_NOT; // intangible
	pev->takedamage = DAMAGE_NO;

	UTIL_ScreenShake(pTrace->vecEndPos, 25, 150, 1, 3000);

	mp->m_bTargetBombed = true;

	if (mp->IsCareer())
	{
		if (TheCareerTasks != NULL)
		{
			TheCareerTasks->LatchRoundEndMessage();
		}
	}

	m_bJustBlew = true;
	mp->CheckWinConditions();

	// Pull out of the wall a bit
	if (pTrace->flFraction != 1.0f)
	{
		pev->origin = pTrace->vecEndPos + (pTrace->vecPlaneNormal * (pev->dmg - 24.0f) * 0.6f);
	}

	int iContents = UTIL_PointContents(pev->origin);

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_SPRITE);
		WRITE_COORD(pev->origin.x);
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z - 10.0f);
		WRITE_SHORT(g_sModelIndexFireball3);
		WRITE_BYTE((pev->dmg - 275.0f) * 0.6f);
		WRITE_BYTE(150);
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_SPRITE);
		WRITE_COORD(pev->origin.x + RANDOM_FLOAT(-512, 512));
		WRITE_COORD(pev->origin.y + RANDOM_FLOAT(-512, 512));
		WRITE_COORD(pev->origin.z + RANDOM_FLOAT(-10, 10));
		WRITE_SHORT(g_sModelIndexFireball2);
		WRITE_BYTE((pev->dmg - 275.0f) * 0.6f);
		WRITE_BYTE(150);
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_SPRITE);
		WRITE_COORD(pev->origin.x + RANDOM_FLOAT(-512, 512));
		WRITE_COORD(pev->origin.y + RANDOM_FLOAT(-512, 512));
		WRITE_COORD(pev->origin.z + RANDOM_FLOAT(-10, 10));
		WRITE_SHORT(g_sModelIndexFireball3);
		WRITE_BYTE((pev->dmg - 275.0f) * 0.6f);
		WRITE_BYTE(150);
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_SPRITE);
		WRITE_COORD(pev->origin.x + RANDOM_FLOAT(-512, 512));
		WRITE_COORD(pev->origin.y + RANDOM_FLOAT(-512, 512));
		WRITE_COORD(pev->origin.z + RANDOM_FLOAT(-10, 10));
		WRITE_SHORT(g_sModelIndexFireball);
		WRITE_BYTE((pev->dmg - 275.0f) * 0.6f);
		WRITE_BYTE(17);
	MESSAGE_END();

	// Sound! for everyone
	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "weapons/c4_explode1.wav", VOL_NORM, 0.25);
	CSoundEnt::InsertSound(bits_SOUND_COMBAT, pev->origin, NORMAL_EXPLOSION_VOLUME, 3s);

	entvars_t *pevOwner;
	if (pev->owner)
		pevOwner = VARS(pev->owner);
	else
		pevOwner = NULL;

	pev->owner = NULL;
	RadiusDamage(pev, pevOwner, mp->m_flBombRadius, CLASS_NONE, bitsDamageType);

	if (mp->IsCareer())
	{
		if (TheCareerTasks != NULL)
		{
			TheCareerTasks->UnlatchRoundEndMessage();
		}
	}

	// tell director about it
	// send director message, that something important happed here
	MESSAGE_BEGIN(MSG_SPEC, SVC_DIRECTOR);
		WRITE_BYTE(9);		// command length in bytes
		WRITE_BYTE(DRC_CMD_EVENT);	// bomb explode
		WRITE_SHORT(ENTINDEX(edict()));	// index number of primary entity
		WRITE_SHORT(0);		// index number of secondary entity
		WRITE_LONG(15 | DRC_FLAG_FINAL);	// eventflags (priority and flags)
	MESSAGE_END();

	// Decal!
	if (RANDOM_FLOAT(0, 1) < 0.5f)
		UTIL_DecalTrace(pTrace, DECAL_SCORCH1);
	else
		UTIL_DecalTrace(pTrace, DECAL_SCORCH2);

	// TODO: unused
	flRndSound = RANDOM_FLOAT(0, 1);

	switch (RANDOM_LONG(0, 2))
	{
	case 0: EMIT_SOUND(ENT(pev), CHAN_VOICE, "weapons/debris1.wav", 0.55, ATTN_NORM); break;
	case 1: EMIT_SOUND(ENT(pev), CHAN_VOICE, "weapons/debris2.wav", 0.55, ATTN_NORM); break;
	case 2: EMIT_SOUND(ENT(pev), CHAN_VOICE, "weapons/debris3.wav", 0.55, ATTN_NORM); break;
	}

	pev->effects |= EF_NODRAW;
	SetThink(&CGrenade::Smoke2);
	pev->velocity = g_vecZero;
	pev->nextthink = gpGlobals->time + 0.85s;

	if (iContents != CONTENTS_WATER)
	{
		int sparkCount = RANDOM_LONG(0, 3);

		for (int i = 0; i < sparkCount; ++i)
			Create("spark_shower", pev->origin, pTrace->vecPlaneNormal, NULL);
	}
}

void CGrenade::Explode3(TraceResult *pTrace, int bitsDamageType)
{
	float flRndSound; // sound randomizer
	//float damage;

	pev->model = iStringNull; // invisible
	pev->solid = SOLID_NOT; // intangible
	pev->takedamage = DAMAGE_NO;

	if (pTrace->flFraction != 1.0f)
	{
		pev->origin = pTrace->vecEndPos + (pTrace->vecPlaneNormal * (pev->dmg - 24.0f) * 0.6f);
	}

	/* explosion sprite from txt: ExploSpr1 (main blast) / ExploSpr2 (secondary blast) */
	const char *pszFxCfg = m_pszCfg ? m_pszCfg : "weapon_hegrenade";
	int iExplSpr1 = GrenEffectSpr(pszFxCfg, "ExploSpr1", "sprites/fexplo.spr");
	int iExplSpr2 = GrenEffectSpr(pszFxCfg, "ExploSpr2", "sprites/eexplo.spr");
	int iExplScale1 = (int)GREN_Float(pszFxCfg, "ExploScale1", 25.0f);
	int iExplRate1 = (int)GREN_Float(pszFxCfg, "ExploRate1", 30.0f);
	int iExplScale2 = (int)GREN_Float(pszFxCfg, "ExploScale2", 30.0f);
	int iExplRate2 = (int)GREN_Float(pszFxCfg, "ExploRate2", 30.0f);
	if (iExplScale1 < 0) iExplScale1 = 0;
	if (iExplScale1 > 255) iExplScale1 = 255;
	if (iExplRate1 < 0) iExplRate1 = 0;
	if (iExplRate1 > 255) iExplRate1 = 255;
	if (iExplScale2 < 0) iExplScale2 = 0;
	if (iExplScale2 > 255) iExplScale2 = 255;
	if (iExplRate2 < 0) iExplRate2 = 0;
	if (iExplRate2 > 255) iExplRate2 = 255;

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_EXPLOSION);	// This makes a dynamic light and the explosion sprites/sound
		WRITE_COORD(pev->origin.x);		// Send to PAS because of the sound
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z + 20.0f);
		WRITE_SHORT(iExplSpr1);
		WRITE_BYTE(iExplScale1);	// scale * 10
		WRITE_BYTE(iExplRate1);	// framerate
		WRITE_BYTE(TE_EXPLFLAG_NONE);	// flags
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_EXPLOSION);	// This makes a dynamic light and the explosion sprites/sound
		WRITE_COORD(pev->origin.x + RANDOM_FLOAT(-64, 64));	// Send to PAS because of the sound
		WRITE_COORD(pev->origin.y + RANDOM_FLOAT(-64, 64));
		WRITE_COORD(pev->origin.z + RANDOM_FLOAT(30, 35));
		WRITE_SHORT(iExplSpr2);
		WRITE_BYTE(iExplScale2);	// scale * 10
		WRITE_BYTE(iExplRate2);	// framerate
		WRITE_BYTE(TE_EXPLFLAG_NONE);	// flags
	MESSAGE_END();

	// HE explosion screen shake: same approach as the C4 blast (UTIL_ScreenShake),
	// but every parameter comes from the weapon txt so it can be tuned without a rebuild:
	//   ShakeAmp (amplitude), ShakeFreq (frequency), ShakeTime (seconds), ShakeRadius (units)
	{
		const char *pszCfg = m_pszCfg ? m_pszCfg : "weapon_hegrenade";
		float flAmp = GREN_Float(pszCfg, "ShakeAmp", 25.0f);
		float flFreq = GREN_Float(pszCfg, "ShakeFreq", 150.0f);
		float flTime = GREN_Float(pszCfg, "ShakeTime", 1.0f);
		float flRadius = GREN_Float(pszCfg, "ShakeRadius", 1000.0f);

		// no on/off switch: every HE blast shakes, amplitude 0 in txt is the only way out
		if (flAmp > 0.0f)
			UTIL_ScreenShake(pev->origin, flAmp, flFreq, flTime, flRadius);
	}

	CSoundEnt::InsertSound(bits_SOUND_COMBAT, pev->origin, NORMAL_EXPLOSION_VOLUME, 3s);

	entvars_t *pevOwner;
	if (pev->owner)
		pevOwner = VARS(pev->owner);
	else
		pevOwner = NULL;

	if (TheBots != NULL)
	{
		TheBots->OnEvent(EVENT_HE_GRENADE_EXPLODED, CBaseEntity::Instance(pev->owner));
	}

	pev->owner = NULL;

	// explosion damage from txt (live tweak); <=0 falls back to spawn value / official
	float flDmg = pev->dmg;
	if (g_pModRunning->DamageTrack() == DT_ZB || g_pModRunning->DamageTrack() == DT_ZBS)
		flDmg = GREN_Float(m_pszCfg ? m_pszCfg : "weapon_hegrenade", "DamageZB", 100.0f);
	else
		flDmg = GREN_Float(m_pszCfg ? m_pszCfg : "weapon_hegrenade", "Damage", 100.0f);

	if (flDmg <= 0.0f)
		flDmg = pev->dmg > 0.0f ? pev->dmg : 100.0f;

	RadiusDamage(pev, pevOwner, flDmg, CLASS_NONE, bitsDamageType);

	if (RANDOM_FLOAT(0, 1) < 0.5f)
		UTIL_DecalTrace(pTrace, DECAL_SCORCH1);
	else
		UTIL_DecalTrace(pTrace, DECAL_SCORCH2);

	// TODO: unused
	flRndSound = RANDOM_FLOAT(0, 1);

	/* single HE blast sound from scripts/weapon_hegrenade.txt */
	EMIT_SOUND(ENT(pev), CHAN_VOICE, GREN_Str("weapon_hegrenade", "ExploSnd", "weapons/debris1.wav"), GREN_Float("weapon_hegrenade", "ExploVol", 0.55f), ATTN_NORM);

	pev->effects |= EF_NODRAW;
	SetThink(&CGrenade::Smoke3_C);
	pev->velocity = g_vecZero;
	pev->nextthink = gpGlobals->time + 0.55s;
	int sparkCount = RANDOM_LONG(0, 3);

	for (int i = 0; i < sparkCount; ++i)
		Create("spark_shower", pev->origin, pTrace->vecPlaneNormal, NULL);
}

NOXREF void CGrenade::SG_Explode(TraceResult *pTrace, int bitsDamageType)
{
	float flRndSound; // sound randomizer
	//entvars_t *pevOwner;

	pev->model = iStringNull; // invisible
	pev->solid = SOLID_NOT; // intangible

	pev->takedamage = DAMAGE_NO;

	if (pTrace->flFraction != 1.0f)
	{
		pev->origin = pTrace->vecEndPos + (pTrace->vecPlaneNormal * (pev->dmg - 24.0f) * 0.6f);
	}

	int iContents = UTIL_PointContents(pev->origin);
	CSoundEnt::InsertSound(bits_SOUND_COMBAT, pev->origin, NORMAL_EXPLOSION_VOLUME, 3s);

	// can't traceline attack owner if this is set
	pev->owner = NULL;

	if (RANDOM_FLOAT(0, 1) < 0.5f)
		UTIL_DecalTrace(pTrace, DECAL_SCORCH1);
	else
		UTIL_DecalTrace(pTrace, DECAL_SCORCH2);

	// TODO: unused
	flRndSound = RANDOM_FLOAT(0, 1);

	/* single flashbang blast sound from scripts/weapon_flashbang.txt */
	EMIT_SOUND(ENT(pev), CHAN_VOICE, GREN_Str("weapon_flashbang", "ExploSnd", "weapons/flashbang-1.wav"), GREN_Float("weapon_flashbang", "ExploVol", 0.55f), ATTN_NORM);

	pev->effects |= EF_NODRAW;
	SetThink(&CGrenade::Smoke);
	pev->velocity = g_vecZero;
	pev->nextthink = gpGlobals->time + 0.1s;

	if (iContents != CONTENTS_WATER)
	{
		int sparkCount = RANDOM_LONG(0, 3);

		for (int i = 0; i < sparkCount; ++i)
			Create("spark_shower", pev->origin, pTrace->vecPlaneNormal, NULL);
	}
}

void CGrenade::Smoke3_C()
{
	/* smoke puff sprite from txt: SmokeSpr (flashbang / HE after-blast smoke) */
	const char *pszPuffCfg = m_pszCfg ? m_pszCfg : "weapon_flashbang";
	int iSmokeSpr = GrenEffectSpr(pszPuffCfg, "SmokeSpr", "sprites/steam1.spr");
	int iSmokeScale = (int)GREN_Float(pszPuffCfg, "SmokeScale", 35.0f);
	int iSmokeRate = (int)GREN_Float(pszPuffCfg, "SmokeRate", 5.0f);
	if (iSmokeScale < 0) iSmokeScale = 0;
	if (iSmokeScale > 255) iSmokeScale = 255;
	if (iSmokeRate < 0) iSmokeRate = 0;
	if (iSmokeRate > 255) iSmokeRate = 255;

	if (UTIL_PointContents(pev->origin) == CONTENTS_WATER)
	{
		UTIL_Bubbles(pev->origin - Vector(64, 64, 64), pev->origin + Vector(64, 64, 64), 100);
	}
	else
	{
		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(TE_SMOKE);
			WRITE_COORD(pev->origin.x);
			WRITE_COORD(pev->origin.y);
			WRITE_COORD(pev->origin.z - 5.0f);
			WRITE_SHORT(iSmokeSpr);
			WRITE_BYTE(iSmokeScale + RANDOM_LONG(0, 10)); // scale * 10
			WRITE_BYTE(iSmokeRate); // framerate
		MESSAGE_END();
	}

	UTIL_Remove(this);
}

void CGrenade::Smoke3_B()
{
	/* smoke puff sprite from txt: SmokeSpr (flashbang / HE after-blast smoke) */
	const char *pszPuffCfg = m_pszCfg ? m_pszCfg : "weapon_flashbang";
	int iSmokeSpr = GrenEffectSpr(pszPuffCfg, "SmokeSpr", "sprites/steam1.spr");
	int iSmokeScale = (int)GREN_Float(pszPuffCfg, "SmokeScale", 15.0f);
	int iSmokeRate = (int)GREN_Float(pszPuffCfg, "SmokeRate", 10.0f);
	if (iSmokeScale < 0) iSmokeScale = 0;
	if (iSmokeScale > 255) iSmokeScale = 255;
	if (iSmokeRate < 0) iSmokeRate = 0;
	if (iSmokeRate > 255) iSmokeRate = 255;

	if (UTIL_PointContents(pev->origin) == CONTENTS_WATER)
	{
		UTIL_Bubbles(pev->origin - Vector(64, 64, 64), pev->origin + Vector(64, 64, 64), 100);
	}
	else
	{
		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(TE_SMOKE);
			WRITE_COORD(pev->origin.x + RANDOM_FLOAT(-128, 128));
			WRITE_COORD(pev->origin.y + RANDOM_FLOAT(-128, 128));
			WRITE_COORD(pev->origin.z + RANDOM_FLOAT(-10, 10));
			WRITE_SHORT(iSmokeSpr);
			WRITE_BYTE(iSmokeScale + RANDOM_LONG(0, 10)); // scale * 10
			WRITE_BYTE(iSmokeRate); // framerate
		MESSAGE_END();
	}

	pev->nextthink = gpGlobals->time + 0.15s;
	SetThink(&CGrenade::Smoke3_A);
}

void CGrenade::Smoke3_A()
{
	/* smoke puff sprite from txt: SmokeSpr (flashbang / HE after-blast smoke) */
	const char *pszPuffCfg = m_pszCfg ? m_pszCfg : "weapon_flashbang";
	int iSmokeSpr = GrenEffectSpr(pszPuffCfg, "SmokeSpr", "sprites/steam1.spr");
	int iSmokeScale = (int)GREN_Float(pszPuffCfg, "SmokeScale", 15.0f);
	int iSmokeRate = (int)GREN_Float(pszPuffCfg, "SmokeRate", 12.0f);
	if (iSmokeScale < 0) iSmokeScale = 0;
	if (iSmokeScale > 255) iSmokeScale = 255;
	if (iSmokeRate < 0) iSmokeRate = 0;
	if (iSmokeRate > 255) iSmokeRate = 255;

	if (UTIL_PointContents(pev->origin) == CONTENTS_WATER)
	{
		UTIL_Bubbles(pev->origin - Vector(64, 64, 64), pev->origin + Vector(64, 64, 64), 100);
	}
	else
	{
		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(TE_SMOKE);
			WRITE_COORD(pev->origin.x + RANDOM_FLOAT(-128, 128));
			WRITE_COORD(pev->origin.y + RANDOM_FLOAT(-128, 128));
			WRITE_COORD(pev->origin.z + RANDOM_FLOAT(-10, 10));
			WRITE_SHORT(iSmokeSpr);
			WRITE_BYTE(iSmokeScale + RANDOM_LONG(0, 10)); // scale * 10
			WRITE_BYTE(iSmokeRate); // framerate
		MESSAGE_END();
	}
}

void CGrenade::Smoke2()
{
	if (UTIL_PointContents(pev->origin) == CONTENTS_WATER)
	{
		UTIL_Bubbles(pev->origin - Vector(64, 64, 64), pev->origin + Vector(64, 64, 64), 100);
	}
	else
	{
		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(TE_SMOKE);
			WRITE_COORD(pev->origin.x);
			WRITE_COORD(pev->origin.y);
			WRITE_COORD(pev->origin.z);
			WRITE_SHORT(g_sModelIndexSmoke);
			WRITE_BYTE(150); // scale * 10
			WRITE_BYTE(8); // framerate
		MESSAGE_END();
	}

	UTIL_Remove(this);
}

void CGrenade::Smoke()
{
	/* smoke puff sprite from txt: SmokeSpr (flashbang / HE after-blast smoke) */
	const char *pszPuffCfg = m_pszCfg ? m_pszCfg : "weapon_flashbang";
	int iSmokeSpr = GrenEffectSpr(pszPuffCfg, "SmokeSpr", "sprites/steam1.spr");
	int iSmokeScale = (int)GREN_Float(pszPuffCfg, "SmokeScale", 25.0f);
	int iSmokeRate = (int)GREN_Float(pszPuffCfg, "SmokeRate", 6.0f);
	if (iSmokeScale < 0) iSmokeScale = 0;
	if (iSmokeScale > 255) iSmokeScale = 255;
	if (iSmokeRate < 0) iSmokeRate = 0;
	if (iSmokeRate > 255) iSmokeRate = 255;

	if (UTIL_PointContents(pev->origin) == CONTENTS_WATER)
	{
		UTIL_Bubbles(pev->origin - Vector(64, 64, 64), pev->origin + Vector(64, 64, 64), 100);
	}
	else
	{
		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(TE_SMOKE);
			WRITE_COORD(pev->origin.x);
			WRITE_COORD(pev->origin.y);
			WRITE_COORD(pev->origin.z);
			WRITE_SHORT(iSmokeSpr);
			WRITE_BYTE(iSmokeScale); // scale * 10
			WRITE_BYTE(iSmokeRate); // framerate
		MESSAGE_END();
	}

	UTIL_Remove(this);
}

void CGrenade::SG_Smoke()
{
	int iMaxSmokePuffs = 100;
	float flSmokeInterval;

	if (UTIL_PointContents(pev->origin) == CONTENTS_WATER)
	{
		UTIL_Bubbles(pev->origin - Vector(64, 64, 64), pev->origin + Vector(64, 64, 64), 100);
	}
	else
	{
		Vector origin, angle;
		float x_old, y_old, R_angle;

		UTIL_MakeVectors(pev->angles);

		origin = gpGlobals->v_forward * RANDOM_FLOAT(3, 8);

		flSmokeInterval = RANDOM_FLOAT(1.5, 3.5) * iMaxSmokePuffs;

		R_angle = m_angle / (180.00433335 / M_PI);

		x_old = cos((float)R_angle);
		y_old = sin((float)R_angle);

		angle.x = origin.x * x_old - origin.y * y_old;
		angle.y = origin.x * y_old + origin.y * x_old;

		m_angle = (m_angle + 30) % 360;

		/* rolling smoke: official createsmoke.sc event (bparam2=6 -> one black puff per second) */
		PLAYBACK_EVENT_FULL(0, NULL, m_usEvent, 0, pev->origin, m_vSmokeDetonate, angle.x, angle.y, flSmokeInterval, 4, m_bLightSmoke, 6);
	}

	if (m_SGSmoke <= 20)
	{
		pev->nextthink = gpGlobals->time + 1.0s;
		SetThink(&CGrenade::SG_Smoke);
		++m_SGSmoke;
	}
	else
	{
		pev->effects |= EF_NODRAW;

		if (TheBots != NULL)
		{
			TheBots->RemoveGrenade(this);
		}
		UTIL_Remove(this);
	}
}

void CGrenade::Killed(entvars_t *pevAttacker, int iGib)
{
	Detonate();
}

// Timed grenade, this think is called when time runs out.

void CGrenade::DetonateUse(CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value)
{
	SetThink(&CGrenade::Detonate);
	pev->nextthink = gpGlobals->time;
}

void CGrenade::PreDetonate()
{
	CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin, 400, 0.3s);

	SetThink(&CGrenade::Detonate);
	pev->nextthink = gpGlobals->time + 1.0s;
}

void CGrenade::Detonate()
{
	TraceResult tr;
	Vector vecSpot; // trace starts here!

	vecSpot = pev->origin + Vector(0, 0, 8);
	UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -40), ignore_monsters, ENT(pev), &tr);
	Explode(&tr, DMG_BLAST);
}

// â€”â€” çƒŸé›¾ä½“ç§¯ç™»è®°è¡¨ â€”â€”
namespace
{
	struct SmokeVol { Vector center; time_point_t expire; bool used; };
	static SmokeVol g_SmokeVols[16];
}

void SmokeVolume_Add( const Vector &vecCenter, float flDuration )
{
	int slot = -1;
	for( int i = 0; i < 16; i++ )
	{
		if( !g_SmokeVols[i].used || g_SmokeVols[i].expire < gpGlobals->time )
		{
			slot = i;
			break;
		}
	}
	if( slot < 0 )
		slot = 0;

	g_SmokeVols[slot].center = vecCenter;
	g_SmokeVols[slot].expire = gpGlobals->time + duration_t( flDuration );
	g_SmokeVols[slot].used = true;
}

bool SmokeVolume_Test( const Vector &vecPoint )
{
	for( int i = 0; i < 16; i++ )
	{
		if( !g_SmokeVols[i].used || g_SmokeVols[i].expire < gpGlobals->time )
			continue;

		if( ( g_SmokeVols[i].center - vecPoint ).Length() <= SMOKE_KILL_RADIUS )
			return true;
	}
	return false;
}

void SmokeVolume_Clear( void )
{
	for( int i = 0; i < 16; i++ )
		g_SmokeVols[i].used = false;
}

void CGrenade::SG_Detonate()
{
	TraceResult tr;
	Vector vecSpot;
	edict_t *pentFind = NULL;

	vecSpot = pev->origin + Vector(0, 0, 8);

	UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -40), ignore_monsters, ENT(pev), &tr);

	if (TheBots != NULL)
	{
		TheBots->OnEvent(EVENT_SMOKE_GRENADE_EXPLODED, CBaseEntity::Instance(pev->owner));
		TheBots->AddGrenade(WEAPON_SMOKEGRENADE, this);
	}

	/* smoke blast sound from scripts/weapon_smokegrenade.txt */
	EMIT_SOUND(ENT(pev), CHAN_WEAPON, GREN_Str("weapon_smokegrenade", "ExploSnd", "weapons/sg_explode.wav"), GREN_Float("weapon_smokegrenade", "ExploVol", 1.0f), ATTN_NORM);

	while ((pentFind = FIND_ENTITY_BY_CLASSNAME(pentFind, "grenade")) != NULL)
	{
		if (FNullEnt(pentFind))
			break;

		CBaseEntity *pEnt = CBaseEntity::Instance(pentFind);

		if (pEnt)
		{
			//float
			float fDistance = (pEnt->pev->origin - pev->origin).Length();

			if (fDistance != 0.0f && fDistance <= 250.0f)
			{
				if (gpGlobals->time > pEnt->pev->dmgtime)
				{
					m_bLightSmoke = true;
				}
			}
		}
	}

	m_bDetonated = true;
	/* initial smoke cloud: official createsmoke.sc event (bparam2=0 -> 20 gas puffs);
	   sprite / count / size / life all come from scripts/weapon_smokegrenade.txt (client reads it) */
	PLAYBACK_EVENT_FULL(0, NULL, m_usEvent, 0, pev->origin, (float *)&g_vecZero, 0, 0, 0, 1, m_bLightSmoke, 0);

	m_vSmokeDetonate = pev->origin;

	// ç™»è®°çƒŸé›¾ä½“ç§¯ï¼šæ»šåŠ¨çƒŸé›¾çº¦æŒç»­ 20 ç§’
	SmokeVolume_Add( m_vSmokeDetonate, 20.0f );

	pev->velocity.x = RANDOM_FLOAT(-175, 175);
	pev->velocity.y = RANDOM_FLOAT(-175, 175);
	pev->velocity.z = RANDOM_FLOAT(250, 350);

	pev->nextthink = gpGlobals->time + 0.1s;
	SetThink(&CGrenade::SG_Smoke);
}

void CGrenade::Detonate2()
{
	TraceResult tr;
	Vector vecSpot;// trace starts here!

	vecSpot = pev->origin + Vector(0, 0, 8);

	UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -40), ignore_monsters, ENT(pev), &tr);
	Explode2(&tr, DMG_BLAST);
}

void CGrenade::Detonate3()
{
	TraceResult tr;
	Vector vecSpot;// trace starts here!

	vecSpot = pev->origin + Vector(0, 0, 8);
	UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -40), ignore_monsters, ENT(pev), &tr);
	Explode3(&tr, DMG_EXPLOSION);
}

void CGrenade::ZombieBombExplosion()
{
	Vector vecSpot;// trace starts here!

	vecSpot = pev->origin - Vector(0, 0, 20.0);

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
	WRITE_BYTE(TE_EXPLOSION);	// This makes a dynamic light and the explosion sprites/sound
	WRITE_COORD(pev->origin.x);		// Send to PAS because of the sound
	WRITE_COORD(pev->origin.y);
	WRITE_COORD(pev->origin.z);
	WRITE_SHORT(g_sModelIndexZombiebomb_exp);
	WRITE_BYTE(40);			// scale * 10
	WRITE_BYTE(30);		// framerate
	WRITE_BYTE(TE_EXPLFLAG_NODLIGHTS | TE_EXPLFLAG_NOPARTICLES | TE_EXPLFLAG_NOSOUND);	// flags
	MESSAGE_END();

	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "zombi/zombi_bomb_exp.wav", 0.25, ATTN_NORM);
	entvars_t* pevAttacker = VARS(pev->owner);
	sv::CGrenade::ZombieBombKnockback(vecSpot, pev, pevAttacker);

	pev->effects = EF_NODRAW;
	pev->flags |= FL_KILLME;
}
// Contact grenade, explode when it touches something

void CGrenade::ExplodeTouch(CBaseEntity *pOther)
{
	TraceResult tr;
	Vector vecSpot; // trace starts here!

	pev->enemy = pOther->edict();

	vecSpot = pev->origin - pev->velocity.Normalize() * 32.0f;
	UTIL_TraceLine(vecSpot, vecSpot + pev->velocity.Normalize() * 64, ignore_monsters, ENT(pev), &tr);
	Explode(&tr, DMG_BLAST);
}

void CGrenade::DangerSoundThink()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}

	CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin + pev->velocity * 0.5, pev->velocity.Length(), 0.2s);
	pev->nextthink = gpGlobals->time + 0.2s;

	if (pev->waterlevel != 0)
	{
		pev->velocity = pev->velocity * 0.5f;
	}
}

void CGrenade::BounceTouch(CBaseEntity *pOther)
{
	// don't hit the guy that launched this grenade
	if (pOther->edict() == pev->owner)
		return;

	if (FClassnameIs(pOther->pev, "func_breakable") && pOther->pev->rendermode != kRenderNormal)
	{
		pev->velocity = pev->velocity * -2.0f;
		return;
	}

	Vector vecTestVelocity;

	// this is my heuristic for modulating the grenade velocity because grenades dropped purely vertical
	// or thrown very far tend to slow down too quickly for me to always catch just by testing velocity.
	// trimming the Z velocity a bit seems to help quite a bit.
	vecTestVelocity = pev->velocity;
	vecTestVelocity.z *= 0.7f;

	if (!m_fRegisteredSound && vecTestVelocity.Length() <= 60.0f)
	{
		// grenade is moving really slow. It's probably very close to where it will ultimately stop moving.
		// go ahead and emit the danger sound.

		// register a radius louder than the explosion, so we make sure everyone gets out of the way
		CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin, pev->dmg / 0.4f, 0.3s);
		m_fRegisteredSound = TRUE;
	}

	/* ÂäµØÒ²Ëãµ¯Ìø£ºµØÃæ·´µ¯ÕâÒ»Ö¡ÒýÇæÒÑ¾­ÖÃÉÏ FL_ONGROUND£¬Ô­À´µÄ else ·ÖÖ§»á°ÑÉùÒôÍÌµô£¬
	   ËùÒÔ°´³å»÷ËÙ¶ÈÔÚÕâÀïÏÈ·ÅÒ»´Î£¨ÌùµØ¹ö¶¯Ê±ËÙ¶ÈÒÑ¾­µôµ½ 100 ÒÔÏÂ£¬²»»áÁ¬·¢£© */
	if (pev->velocity.Length() > 100.0f && gpGlobals->time >= m_flLastBounceSnd + 0.15s)
		BounceSound();

	if (pev->flags & FL_ONGROUND)
	{
		// add a bit of static friction
		pev->velocity = pev->velocity * 0.8f;
		pev->sequence = RANDOM_LONG(1, 1);	// TODO: what?
	}
	else
	{
		if (m_iBounceCount >= 10)
		{
			pev->groundentity = ENT(0);
			pev->flags |= FL_ONGROUND;
			pev->velocity = g_vecZero;
		}

		++m_iBounceCount;
	}

	pev->framerate = pev->velocity.Length() / 200.0f;

	if (pev->framerate > 1)
	{
		pev->framerate = 1.0f;
	}
	else if (pev->framerate < 0.5f)
	{
		pev->framerate = 0.0f;
	}
}

void CGrenade::SlideTouch(CBaseEntity *pOther)
{
	// don't hit the guy that launched this grenade
	if (pOther->edict() == pev->owner)
		return;

	if (pev->flags & FL_ONGROUND)
	{
		// add a bit of static friction
		pev->velocity = pev->velocity * 0.95f;
	}
	else
	{
		BounceSound();
	}
}

void CGrenade::BounceSound()
{
	/* single bounce sound from the grenade's own txt (BounceSnd / BounceVol);
	   the path goes through MCFG_Path exactly like the precache call, so the name
	   used here matches the precached entry (case included) */
	const char *pszCfg = m_pszCfg ? m_pszCfg : "weapon_hegrenade";
	const char *pszSnd = MCFG_Path(GREN_Str(pszCfg, "BounceSnd", "weapons/grenade_hit1.wav"));
	if (pszSnd && pszSnd[0])
	{
		m_flLastBounceSnd = gpGlobals->time;
		EMIT_SOUND(ENT(pev), CHAN_VOICE, (char *)pszSnd, GREN_Float(pszCfg, "BounceVol", 0.25f), ATTN_NORM);
	}
}

void CGrenade::TumbleThink()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}

	StudioFrameAdvance();
	pev->nextthink = gpGlobals->time + 0.1s;

	if (pev->dmgtime - 1s < gpGlobals->time)
	{
		CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin + pev->velocity * (pev->dmgtime - gpGlobals->time).count(), 400, 0.1s);
	}

	if (pev->dmgtime <= gpGlobals->time)
	{
		if (pev->dmg <= 40.0f)
		{
			SetThink(&CGrenade::Detonate);
		}
		else
			SetThink(&CGrenade::Detonate3);
	}

	/* landing fallback: ground contact does not always reach BounceTouch, so a real
	   impact (still fast while already ongound) also fires the txt bounce sound */
	if ((pev->flags & FL_ONGROUND) && pev->velocity.Length() > 100.0f && gpGlobals->time >= m_flLastBounceSnd + 0.15s)
		BounceSound();

	if (pev->waterlevel != 0)
	{
		pev->velocity = pev->velocity * 0.5f;
		pev->framerate = 0.2f;
	}
}

void CGrenade::ZombieBomb_TumbleThink()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}
	if (!pev->frame)
		pev->animtime = gpGlobals->time;
	if (pev->velocity)
		pev->framerate = 10.0;
	else
		pev->framerate = 0.0;

	pev->nextthink = gpGlobals->time + 0.05s;

	if (pev->dmgtime <= gpGlobals->time)
	{
			SetThink(&CGrenade::ZombieBombExplosion);
	}
}

void CGrenade::SG_TumbleThink()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}

	if (pev->flags & FL_ONGROUND)
	{
		pev->velocity = pev->velocity * 0.95f;
	}

	StudioFrameAdvance();
	pev->nextthink = gpGlobals->time + 0.1s;

	if (pev->dmgtime - 1s < gpGlobals->time)
	{
		CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin + pev->velocity * (pev->dmgtime - gpGlobals->time).count(), 400, 0.1s);
	}

	if (pev->dmgtime <= gpGlobals->time)
	{
		if (pev->flags & FL_ONGROUND)
		{
			SetThink(&CGrenade::SG_Detonate);
		}
	}

	if (pev->waterlevel != 0)
	{
		pev->velocity = pev->velocity * 0.5f;
		pev->framerate = 0.2f;
	}
}

void CGrenade::Spawn()
{
	m_iBounceCount = 0;
	pev->movetype = MOVETYPE_BOUNCE;

	if (pev->classname)
	{
		RemoveEntityHashValue(pev, STRING(pev->classname), CLASSNAME);
	}

	MAKE_STRING_CLASS("grenade", pev);
	AddEntityHashValue(pev, STRING(pev->classname), CLASSNAME);

	m_bIsC4 = false;
	pev->solid = SOLID_BBOX;

	SET_MODEL(ENT(pev), "models/grenade.mdl");
	UTIL_SetSize(pev, Vector(0, 0, 0), Vector(0, 0, 0));

	pev->dmg = 30.0f;
	m_iTrailSprite = PRECACHE_MODEL("sprites/laserbeam.spr");	// æŠ•æŽ·ç‰©é£žè¡Œè½¨è¿¹ sprite
	m_fRegisteredSound = FALSE;
	m_flLastBounceSnd = gpGlobals->time;
}

/* æŠ•æŽ·ç‰© SPR é£žè¡Œè½¨è¿¹ï¼šTE_BEAMFOLLOW è®© laserbeam.spr è·Ÿéšæœ¬å®žä½“ï¼ˆä»¿ weapon_svdex æ¦´å¼¹ï¼‰ */
void CGrenade::StartTrail()
{
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMFOLLOW);
		WRITE_SHORT(this->entindex());
		WRITE_SHORT(m_iTrailSprite);
		WRITE_BYTE(10);		// lifeï¼ˆå¸§ï¼‰
		WRITE_BYTE(4);		// å®½åº¦
		WRITE_BYTE(255);	// r
		WRITE_BYTE(255);	// g
		WRITE_BYTE(255);	// b
		WRITE_BYTE(255);	// alpha
	MESSAGE_END();
}

/* shared grenade trail: sprite / width / life / color are read from scripts/weapon_xxx.txt */
void CGrenade::StartTrailConfigured()
{
	const char *pszCfg = m_pszCfg ? m_pszCfg : "weapon_hegrenade";

	if (GREN_Float(pszCfg, "TrailEnabled", 1.0f) <= 0.0f)
		return;

	const char *pszSpr = GREN_Str(pszCfg, "TrailSpr", "sprites/laserbeam.spr");
	m_iTrailSprite = PRECACHE_MODEL((char *)MCFG_Path(pszSpr));

	int iLife = (int)GREN_Float(pszCfg, "TrailLife", 10.0f);
	int iWidth = (int)GREN_Float(pszCfg, "TrailWidth", 4.0f);
	int iR = (int)GREN_Float(pszCfg, "TrailColorR", 255.0f);
	int iG = (int)GREN_Float(pszCfg, "TrailColorG", 255.0f);
	int iB = (int)GREN_Float(pszCfg, "TrailColorB", 255.0f);
	int iA = (int)GREN_Float(pszCfg, "TrailAlpha", 255.0f);

	if (iLife < 0) iLife = 0;
	if (iLife > 255) iLife = 255;
	if (iWidth < 0) iWidth = 0;
	if (iWidth > 255) iWidth = 255;
	if (iR < 0) iR = 0;
	if (iR > 255) iR = 255;
	if (iG < 0) iG = 0;
	if (iG > 255) iG = 255;
	if (iB < 0) iB = 0;
	if (iB > 255) iB = 255;
	if (iA < 0) iA = 0;
	if (iA > 255) iA = 255;

	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMFOLLOW);
		WRITE_SHORT(this->entindex());
		WRITE_SHORT(m_iTrailSprite);
		WRITE_BYTE(iLife);
		WRITE_BYTE(iWidth);
		WRITE_BYTE(iR);
		WRITE_BYTE(iG);
		WRITE_BYTE(iB);
		WRITE_BYTE(iA);
	MESSAGE_END();
}


NOXREF CGrenade *CGrenade::ShootContact(entvars_t *pevOwner, Vector vecStart, Vector vecVelocity)
{
	CGrenade *pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->Spawn();

	// contact grenades arc lower
	pGrenade->pev->gravity = 0.5f;	// lower gravity since grenade is aerodynamic and engine doesn't know it.

	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = vecVelocity;
	pGrenade->pev->angles = UTIL_VecToAngles(pGrenade->pev->velocity);
	pGrenade->pev->owner = ENT(pevOwner);

	// make monsters afaid of it while in the air
	pGrenade->SetThink(&CGrenade::DangerSoundThink);
	pGrenade->pev->nextthink = gpGlobals->time;

	// Tumble in air
	pGrenade->pev->avelocity.x = RANDOM_FLOAT(-100, -500);

	// Explode on contact
	pGrenade->SetTouch(&CGrenade::ExplodeTouch);

	pGrenade->pev->dmg = gSkillData.plrDmgM203Grenade;
	pGrenade->m_bJustBlew = true;

	// æŽ¥è§¦æ‰‹é›·é£žè¡Œè½¨è¿¹
	pGrenade->StartTrailConfigured();

	return pGrenade;
}

CGrenade *CGrenade::ShootTimed2(entvars_t *pevOwner, Vector vecStart, Vector vecVelocity, duration_t time, int iTeam, unsigned short usEvent)
{
	CGrenade *pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->Spawn();

	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = vecVelocity;
	pGrenade->pev->angles = pevOwner->angles;
	pGrenade->pev->owner = ENT(pevOwner);

	pGrenade->m_usEvent = usEvent;

	pGrenade->SetTouch(&CGrenade::BounceTouch);

	pGrenade->pev->dmgtime = gpGlobals->time + time;
	pGrenade->SetThink(&CGrenade::TumbleThink);
	pGrenade->pev->nextthink = gpGlobals->time + 0.1s;

	pGrenade->pev->sequence = RANDOM_LONG(3, 6);
	pGrenade->pev->framerate = 1.0f;

	pGrenade->m_bJustBlew = true;

	/* arc data from txt: gravity / friction (defaults keep the official values) */
	float flGravHe = GREN_Float("weapon_hegrenade", "Gravity", 0.55f);
	float flFricHe = GREN_Float("weapon_hegrenade", "Friction", 0.7f);
	pGrenade->pev->gravity = (flGravHe > 0.0f) ? flGravHe : 0.55f;
	pGrenade->pev->friction = (flFricHe > 0.0f) ? flFricHe : 0.7f;

	pGrenade->m_iTeam = iTeam;
	pGrenade->m_pszCfg = "weapon_hegrenade";

	SET_MODEL(ENT(pGrenade->pev), (char *)MCFG_Path(GREN_Str("weapon_hegrenade", "WModel", "models/w_hegrenade.mdl")));	// WModel from txt

	// damage from txt: ZB/ZBS use DamageZB, else Damage; <=0 falls back to official 100
	float flDmgCfg = 100.0f;
	if (g_pModRunning->DamageTrack() == DT_ZB || g_pModRunning->DamageTrack() == DT_ZBS)
		flDmgCfg = GREN_Float(pGrenade->m_pszCfg, "DamageZB", 100.0f);
	else
		flDmgCfg = GREN_Float(pGrenade->m_pszCfg, "Damage", 100.0f);

	if (flDmgCfg <= 0.0f)
		flDmgCfg = 100.0f;

	pGrenade->pev->dmg = flDmgCfg;

	// HE æ‰‹é›·é£žè¡Œè½¨è¿¹
	pGrenade->StartTrailConfigured();

	return pGrenade;
}

CGrenade *CGrenade::ShootTimed(entvars_t *pevOwner, Vector vecStart, Vector vecVelocity, duration_t time)
{
	CGrenade *pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->Spawn();

	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = vecVelocity;
	pGrenade->pev->angles = pevOwner->angles;
	pGrenade->pev->owner = ENT(pevOwner);

	// Bounce if touched
	pGrenade->SetTouch(&CGrenade::BounceTouch);

	// Take one second off of the desired detonation time and set the think to PreDetonate. PreDetonate
	// will insert a DANGER sound into the world sound list and delay detonation for one second so that
	// the grenade explodes after the exact amount of time specified in the call to ShootTimed().

	pGrenade->pev->dmgtime = gpGlobals->time + time;
	pGrenade->SetThink(&CGrenade::TumbleThink);
	pGrenade->pev->nextthink = gpGlobals->time + 0.1s;

	if (time < 0.1s)
	{
		pGrenade->pev->nextthink = gpGlobals->time;
		pGrenade->pev->velocity = Vector(0, 0, 0);
	}

	pGrenade->pev->sequence = RANDOM_LONG(3, 6);
	pGrenade->pev->framerate = 1.0f;

	pGrenade->m_bJustBlew = true;

	/* arc data from txt: gravity / friction (defaults keep the official values) */
	float flGravFb = GREN_Float("weapon_flashbang", "Gravity", 0.5f);
	float flFricFb = GREN_Float("weapon_flashbang", "Friction", 0.8f);
	pGrenade->pev->gravity = (flGravFb > 0.0f) ? flGravFb : 0.5f;
	pGrenade->pev->friction = (flFricFb > 0.0f) ? flFricFb : 0.8f;

	SET_MODEL(ENT(pGrenade->pev), (char *)MCFG_Path(GREN_Str("weapon_flashbang", "WModel", "models/w_flashbang.mdl")));	// WModel from txt
	pGrenade->m_pszCfg = "weapon_flashbang";

	float flFbDmg = GREN_Float(pGrenade->m_pszCfg, "Damage", 35.0f);
	if (flFbDmg <= 0.0f)
		flFbDmg = 35.0f;
	pGrenade->pev->dmg = flFbDmg;

	// é—ªå…‰å¼¹é£žè¡Œè½¨è¿¹
	pGrenade->StartTrail();

	return pGrenade;
}

CGrenade* CGrenade::ShootZombieBomb(entvars_t* pevOwner, Vector vecStart, Vector vecVelocity, duration_t time, int iTeam, unsigned short usEvent)
{
	CGrenade* pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->Spawn();

	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = vecVelocity;
	pGrenade->pev->angles = pevOwner->angles;
	pGrenade->pev->owner = ENT(pevOwner);

	//pGrenade->m_usEvent = usEvent;

	pGrenade->SetTouch(&CGrenade::BounceTouch);

	pGrenade->pev->sequence = RANDOM_LONG(1, 3);
	pGrenade->pev->frame = 0.0;
	pGrenade->pev->framerate = 10.0f;
	pGrenade->pev->animtime = gpGlobals->time;
	pGrenade->pev->nextthink = gpGlobals->time + 0.05s;
	pGrenade->pev->dmgtime = gpGlobals->time + time;
	pGrenade->SetThink(&CGrenade::ZombieBomb_TumbleThink);



	pGrenade->m_bJustBlew = true;

	pGrenade->pev->gravity = 0.55f;
	pGrenade->pev->friction = 0.7f;

	pGrenade->m_iTeam = iTeam;

	SET_MODEL(ENT(pGrenade->pev), "models/w_zombibomb.mdl");

	return pGrenade;
}


CGrenade* CGrenade::ShootMolotov(entvars_t* pevOwner, Vector vecStart, Vector vecVelocity, duration_t time, unsigned short usEvent)
{
	CGrenade* pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->Spawn();

	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = vecVelocity;
	pGrenade->pev->angles = pevOwner->angles;
	pGrenade->pev->owner = ENT(pevOwner);
	pGrenade->m_usEvent = usEvent;
	pGrenade->m_bLightSmoke = false;
	pGrenade->m_bDetonated = false;
	pGrenade->SetTouch(&CGrenade::FB_BounceTouch);
	pGrenade->pev->dmgtime = gpGlobals->time + time;
	pGrenade->SetThink(&CGrenade::FB_TumbleThink);
	pGrenade->pev->nextthink = gpGlobals->time + 0.1s;

	if (time < 0.1s)
	{
		pGrenade->pev->nextthink = gpGlobals->time;
		pGrenade->pev->velocity = Vector(0, 0, 0);
	}

	pGrenade->pev->sequence = RANDOM_LONG(4, 6);
	pGrenade->pev->framerate = 1.0f;
	pGrenade->m_bJustBlew = true;
	pGrenade->pev->gravity = 0.5f;
	pGrenade->pev->friction = 0.8f;

	SET_MODEL(ENT(pGrenade->pev), "models/w_molotov.mdl");
	pGrenade->pev->dmg = 35.0f;

	return pGrenade;
}

void CGrenade::FB_BounceTouch(CBaseEntity* pOther)
{
	// don't hit the guy that launched this grenade
	if (pOther->edict() == pev->owner)
		return;

	if (FClassnameIs(pOther->pev, "func_breakable"))
	{
		return;
	}
	// don't detonate on ladders
	if (FClassnameIs(pOther->pev, "func_ladder"))
	{
		return;
	}


	// this is my heuristic for modulating the grenade velocity because grenades dropped purely vertical
	// or thrown very far tend to slow down too quickly for me to always catch just by testing velocity.
	// trimming the Z velocity a bit seems to help quite a bit.
	Vector vecTestVelocity;
	vecTestVelocity = pev->velocity;
	vecTestVelocity.z *= 0.7f;

	if (!m_fRegisteredSound && vecTestVelocity.Length() <= 60.0f)
	{
		// grenade is moving really slow. It's probably very close to where it will ultimately stop moving.
		// go ahead and emit the danger sound.

		// register a radius louder than the explosion, so we make sure everyone gets out of the way
		CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin, pev->dmg / 0.4f, 0.3s);
		m_fRegisteredSound = TRUE;
	}

	if (pev->flags & FL_ONGROUND)
	{
		// add a bit of static friction
		pev->velocity = pev->velocity * 0.8f;
		pev->sequence = RANDOM_LONG(1, 1);	// TODO: what?
	}
	else
	{
		if (m_iBounceCount < 5)
		{
			// play bounce sound
			BounceSound();
		}

		if (m_iBounceCount >= 10)
		{
			pev->groundentity = ENT(0);
			pev->flags |= FL_ONGROUND;
			pev->velocity = g_vecZero;
		}

		++m_iBounceCount;
	}

	pev->framerate = pev->velocity.Length() / 200.0f;

	if (pev->framerate > 1)
	{
		pev->framerate = 1.0f;
	}
	else if (pev->framerate < 0.5f)
	{
		pev->framerate = 0.0f;
	}

	Vector vecSpot;// trace starts here!
	TraceResult tr;

	vecSpot = pev->origin + Vector(0, 0, 8);
	UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -40), ignore_monsters, ENT(pev), &tr);
	if (tr.flFraction < 1)
	{
		CBaseEntity* pHit = CBaseEntity::Instance(tr.pHit);
		if (pHit->IsPlayer())
		{
			return;
		}
		else
		{
			// only detonate on surfaces less steep than this
			const float kMinCos = cosf(30.0f * M_PI /180.0f);
			if (tr.vecPlaneNormal.z >= kMinCos)
			{
				CGrenade::FB_Detonate();
			}
		}
	}

}


void CGrenade::FB_TumbleThink()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}

	StudioFrameAdvance();
	pev->nextthink = gpGlobals->time + 0.1s;

	if (pev->dmgtime - 1s < gpGlobals->time)
	{
		CSoundEnt::InsertSound(bits_SOUND_DANGER, pev->origin + pev->velocity * (pev->dmgtime - gpGlobals->time).count(), 400, 0.1s);
	}

	if (pev->dmgtime <= gpGlobals->time)
	{
		CGrenade::FB_Detonate();
	}

	if (pev->waterlevel != 0)
	{
		pev->velocity = pev->velocity * 0.5f;
		pev->framerate = 0.2f;
	}
}

void CGrenade::FB_Detonate()
{
	TraceResult tr;
	Vector vecSpot;// trace starts here!

	vecSpot = pev->origin + Vector(0, 0, 8);
	UTIL_TraceLine(vecSpot, vecSpot + Vector(0, 0, -40), ignore_monsters, ENT(pev), &tr);
	FB_Explode(&tr, DMG_EXPLOSION);
}

void CGrenade::FB_Explode(TraceResult* pTrace, int bitsDamageType)
{
	pev->model = iStringNull; // invisible
	pev->solid = SOLID_NOT; // intangible
	pev->takedamage = DAMAGE_NO;

	switch (RANDOM_LONG(0, 2))
	{
	case 0:	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "weapons/molotov_hit1.wav", 0.25, ATTN_NORM); break;
	case 1:	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "weapons/molotov_hit2.wav", 0.25, ATTN_NORM); break;
	case 2:	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "weapons/molotov_hit3.wav", 0.25, ATTN_NORM); break;
	}

	entvars_t* pevOwner;
	if (pev->owner)
		pevOwner = VARS(pev->owner);
	else
		pevOwner = NULL;

	if (TheBots != NULL)
	{
		TheBots->OnEvent(EVENT_HE_GRENADE_EXPLODED, CBaseEntity::Instance(pev->owner));
	}

	Vector origin;
	origin = pev->origin;
	origin[2] += 25.0;

	Vector forward = { 1, 0, 0 };
	Vector right = { 0, 1, 0 };
	Vector up = { 0, 0, 1 };

	int num = 3;
	float range = 100.0;
	float f = range / num;
	for (int i = -num; i <= num; i++)	//i= -5 10·Ý»ðÑæ
	{
		for (int j = -num; j <= num; j++) //ÓÖ10·Ý
		{
			Vector origin2 = origin;
			origin2 = origin2 + forward * i * f + right * j * f;

			if ((origin2 - origin).Length2D() > range)
				continue;

			//origin2[2] += ((i == 0 && j == 0) ? 45.0 : 5.0);

			origin2[0] += RANDOM_FLOAT(-7.0, 7.0);
			origin2[1] += RANDOM_FLOAT(-7.0, 7.0);
			origin2[2] += 5.0;

			Create("molotov_explosion", origin2, pTrace->vecPlaneNormal, pev->owner);
		}
	}

	pev->effects = EF_NODRAW;
	pev->flags |= FL_KILLME;

	
}

void CGrenade::Use(CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value)
{
	if (!m_bIsC4)
		return;

	CBasePlayer *player = GetClassPtr<CBasePlayer>(pActivator->pev);

	// For CTs to defuse the c4
	if (player->m_iTeam != CT)
	{
		return;
	}

	if (m_bStartDefuse)
	{
		m_fNextDefuse = gpGlobals->time + 0.5s;
		return;
	}

	// freeze the player in place while defusing
	SET_CLIENT_MAXSPEED(player->edict(), 1);

	if (TheBots != NULL)
	{
		TheBots->OnEvent(EVENT_BOMB_DEFUSING, pActivator);
	}

	if (g_pGameRules->IsCareer())
	{
		if (TheCareerTasks != NULL)
		{
			TheCareerTasks->HandleEvent(EVENT_BOMB_DEFUSING);
		}
	}

	if (player->m_bHasDefuser)
	{
		UTIL_LogPrintf("\"%s<%i><%s><CT>\" triggered \"Begin_Bomb_Defuse_With_Kit\"\n",
			STRING(player->pev->netname),
			GETPLAYERUSERID(player->edict()),
			GETPLAYERAUTHID(player->edict()));

		// TODO show messages on clients on event
		ClientPrint(player->pev, HUD_PRINTCENTER, "#Defusing_Bomb_With_Defuse_Kit");
		EMIT_SOUND(ENT(player->pev), CHAN_ITEM, "weapons/c4_disarm.wav", VOL_NORM, ATTN_NORM);

		player->m_bIsDefusing = true;
		m_pBombDefuser = player;
		m_bStartDefuse = true;
		m_flDefuseCountDown = gpGlobals->time + 5.0s;
		m_fNextDefuse = gpGlobals->time + 0.5s;

		// start the progress bar
		player->SetProgressBarTime(5);
	}
	else
	{
		UTIL_LogPrintf("\"%s<%i><%s><CT>\" triggered \"Begin_Bomb_Defuse_Without_Kit\"\n",
			STRING(player->pev->netname),
			GETPLAYERUSERID(player->edict()),
			GETPLAYERAUTHID(player->edict()));

		// TODO show messages on clients on event
		ClientPrint(player->pev, HUD_PRINTCENTER, "#Defusing_Bomb_Without_Defuse_Kit");
		EMIT_SOUND(ENT(player->pev), CHAN_ITEM, "weapons/c4_disarm.wav", VOL_NORM, ATTN_NORM);

		player->m_bIsDefusing = true;
		m_pBombDefuser = player;
		m_bStartDefuse = true;
		m_flDefuseCountDown = gpGlobals->time + 10.0s;
		m_fNextDefuse = gpGlobals->time + 0.5s;

		// start the progress bar
		player->SetProgressBarTime(10);
	}
}

CGrenade *CGrenade::ShootSatchelCharge(entvars_t *pevOwner, Vector vecStart, Vector vecAngles)
{
	CGrenade *pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->pev->movetype = MOVETYPE_TOSS;

	if (pGrenade->pev->classname)
		RemoveEntityHashValue(pGrenade->pev, STRING(pGrenade->pev->classname), CLASSNAME);

	MAKE_STRING_CLASS("grenade", pGrenade->pev);
	AddEntityHashValue(pGrenade->pev, STRING(pGrenade->pev->classname), CLASSNAME);

	pGrenade->pev->solid = SOLID_BBOX;

	// Change this to satchel charge model
	SET_MODEL(ENT(pGrenade->pev), "models/w_c4.mdl");

	UTIL_SetSize(pGrenade->pev, Vector(-3, -6, 0), Vector(3, 6, 8));

	pGrenade->pev->dmg = 100.0f;
	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = g_vecZero;
	pGrenade->pev->angles = vecAngles;
	pGrenade->pev->owner = ENT(pevOwner);

	// Detonate in "time" seconds
	pGrenade->SetThink(&CGrenade::C4Think);
	pGrenade->SetTouch(&CGrenade::C4Touch);
	pGrenade->pev->spawnflags = SF_DETONATE;

	pGrenade->pev->nextthink = gpGlobals->time + 0.1s;
	pGrenade->m_flC4Blow = gpGlobals->time + g_pGameRules->m_iC4Timer;
	pGrenade->m_flNextFreqInterval = std::chrono::seconds(g_pGameRules->m_iC4Timer / 4);
	pGrenade->m_flNextFreq = gpGlobals->time;

	pGrenade->m_iCurWave = 0;
	pGrenade->m_fAttenu = 0;
	pGrenade->m_sBeepName = NULL;
	pGrenade->m_flNextBeep = gpGlobals->time + 0.5s;
	pGrenade->m_bIsC4 = true;
	pGrenade->m_fNextDefuse = {};
	pGrenade->m_bStartDefuse = false;
	pGrenade->m_flNextBlink = gpGlobals->time + 2.0s;

	pGrenade->pev->friction = 0.9f;
	pGrenade->m_bJustBlew = false;

	CBasePlayer *owner = dynamic_cast<CBasePlayer *>(CBasePlayer::Instance(pevOwner));

	if (owner != NULL && owner->IsPlayer())
	{
		pGrenade->m_pentCurBombTarget = owner->m_pentCurBombTarget;
	}
	else
		pGrenade->m_pentCurBombTarget = NULL;

	return pGrenade;
}

CGrenade *CGrenade::ShootSmokeGrenade(entvars_t *pevOwner, Vector vecStart, Vector vecVelocity, duration_t time, unsigned short usEvent)
{
	CGrenade *pGrenade = CreateClassPtr<CGrenade>();
	pGrenade->Spawn();

	UTIL_SetOrigin(pGrenade->pev, vecStart);
	pGrenade->pev->velocity = vecVelocity;
	pGrenade->pev->angles = pevOwner->angles;
	pGrenade->pev->owner = ENT(pevOwner);
	pGrenade->m_usEvent = usEvent;
	pGrenade->m_bLightSmoke = false;
	pGrenade->m_bDetonated = false;
	pGrenade->SetTouch(&CGrenade::BounceTouch);
	pGrenade->pev->dmgtime = gpGlobals->time + time;
	pGrenade->SetThink(&CGrenade::SG_TumbleThink);
	pGrenade->pev->nextthink = gpGlobals->time + 0.1s;

	if (time < 0.1s)
	{
		pGrenade->pev->nextthink = gpGlobals->time;
		pGrenade->pev->velocity = Vector(0, 0, 0);
	}

	pGrenade->pev->sequence = RANDOM_LONG(3, 6);
	pGrenade->pev->framerate = 1.0f;
	pGrenade->m_bJustBlew = true;
	/* arc data from txt: gravity / friction (defaults keep the official values) */
	float flGravSg = GREN_Float("weapon_smokegrenade", "Gravity", 0.5f);
	float flFricSg = GREN_Float("weapon_smokegrenade", "Friction", 0.8f);
	pGrenade->pev->gravity = (flGravSg > 0.0f) ? flGravSg : 0.5f;
	pGrenade->pev->friction = (flFricSg > 0.0f) ? flFricSg : 0.8f;
	pGrenade->m_SGSmoke = 0;

	SET_MODEL(ENT(pGrenade->pev), (char *)MCFG_Path(GREN_Str("weapon_smokegrenade", "WModel", "models/w_smokegrenade.mdl")));	// WModel from txt
	pGrenade->m_pszCfg = "weapon_smokegrenade";

	float flSgDmg = GREN_Float(pGrenade->m_pszCfg, "Damage", 35.0f);
	if (flSgDmg <= 0.0f)
		flSgDmg = 35.0f;
	pGrenade->pev->dmg = flSgDmg;

	// çƒŸé›¾å¼¹é£žè¡Œè½¨è¿¹
	pGrenade->StartTrailConfigured();

	return pGrenade;
}

void AnnounceFlashInterval(float interval, float offset)
{
	if (!g_bIsCzeroGame)
		return;

	MESSAGE_BEGIN(MSG_ALL, gmsgScenarioIcon);
		WRITE_BYTE(1);
		WRITE_STRING("bombticking");
		WRITE_BYTE(255);
		WRITE_SHORT((int)interval);	// interval
		WRITE_SHORT((int)offset);
	MESSAGE_END();
}

void CGrenade::C4Think()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}

	pev->nextthink = gpGlobals->time + 0.12s;

	if (gpGlobals->time >= m_flNextFreq)
	{
		m_flNextFreq = gpGlobals->time + m_flNextFreqInterval;
		m_flNextFreqInterval *= 0.9f;

		switch (m_iCurWave)
		{
		case 0:
			m_sBeepName = "weapons/c4_beep1.wav";
			m_fAttenu = 1.5f;

			AnnounceFlashInterval(139);
			break;
		case 1:
			m_sBeepName = "weapons/c4_beep2.wav";
			m_fAttenu = 1.0f;

			AnnounceFlashInterval(69, 10);
			break;
		case 2:
			m_sBeepName = "weapons/c4_beep3.wav";
			m_fAttenu = 0.8f;

			AnnounceFlashInterval(40);
			break;
		case 3:
			m_sBeepName = "weapons/c4_beep4.wav";
			m_fAttenu = 0.5f;

			AnnounceFlashInterval(30);
			break;
		case 4:
			m_sBeepName = "weapons/c4_beep5.wav";
			m_fAttenu = 0.2f;

			AnnounceFlashInterval(20);
			break;
		}

		++m_iCurWave;
	}

	if (gpGlobals->time >= m_flNextBeep)
	{
		m_flNextBeep = gpGlobals->time + 1.4s;
		EMIT_SOUND(ENT(pev), CHAN_VOICE, m_sBeepName, VOL_NORM, m_fAttenu);

		// let the bots hear the bomb beeping
		// BOTPORT: Emit beep events at same time as client effects
		if (TheBots != NULL)
		{
			TheBots->OnEvent(EVENT_BOMB_BEEP, this);
		}
	}

	if (gpGlobals->time >= m_flNextBlink)
	{
		m_flNextBlink = gpGlobals->time + 2.0s;

		MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, pev->origin);
			WRITE_BYTE(TE_GLOWSPRITE);
			WRITE_COORD(pev->origin.x);
			WRITE_COORD(pev->origin.y);
			WRITE_COORD(pev->origin.z + 5.0f);
			WRITE_SHORT(g_sModelIndexC4Glow);
			WRITE_BYTE(1);
			WRITE_BYTE(3);
			WRITE_BYTE(255);
		MESSAGE_END();
	}

	// If the timer has expired ! blow this bomb up!
	if (gpGlobals->time >= m_flC4Blow)
	{
		if (TheBots != NULL)
		{
			TheBots->OnEvent(EVENT_BOMB_EXPLODED);
		}

		MESSAGE_BEGIN(MSG_ALL, gmsgScenarioIcon);
			WRITE_BYTE(0);
		MESSAGE_END();

		if (m_pentCurBombTarget)
		{
			CBaseEntity *pBombTarget = CBaseEntity::Instance(m_pentCurBombTarget);

			if (pBombTarget)
			{
				pBombTarget->Use(CBaseEntity::Instance(pev->owner), this, USE_TOGGLE, 0);
			}
		}

		CBasePlayer *pBombOwner = dynamic_cast<CBasePlayer *>(CBaseEntity::Instance(pev->owner));
		if (pBombOwner != NULL)
		{
			pBombOwner->pev->frags += 3.0f;
		}

		MESSAGE_BEGIN(MSG_ALL, gmsgBombPickup);
		MESSAGE_END();

		g_pGameRules->m_bBombDropped = false;

		if (pev->waterlevel != 0)
			UTIL_Remove(this);
		else
			SetThink(&CGrenade::Detonate2);
	}

	// if the defusing process has started
	if (m_bStartDefuse && m_pBombDefuser != nullptr)
	{
		CBasePlayer *pPlayer = static_cast<CBasePlayer *>(m_pBombDefuser);

		// if the defusing process has not ended yet
		if (gpGlobals->time < m_flDefuseCountDown)
		{
			int iOnGround = ((m_pBombDefuser->pev->flags & FL_ONGROUND) == FL_ONGROUND);

			// if the bomb defuser has stopped defusing the bomb
			if (gpGlobals->time > m_fNextDefuse || !iOnGround)
			{
				if (!iOnGround)
				{
					ClientPrint(m_pBombDefuser->pev, HUD_PRINTCENTER, "#C4_Defuse_Must_Be_On_Ground");
				}

				// release the player from being frozen
				pPlayer->ResetMaxSpeed();
				pPlayer->m_bIsDefusing = false;

				// cancel the progress bar
				pPlayer->SetProgressBarTime(0);
				m_pBombDefuser = NULL;
				m_bStartDefuse = false;
				m_flDefuseCountDown = {};

				// tell the bots someone has aborted defusing
				if (TheBots != NULL)
				{
					TheBots->OnEvent(EVENT_BOMB_DEFUSE_ABORTED);
				}
			}
		}
		// if the defuse process has ended, kill the c4
		else if (m_pBombDefuser->pev->deadflag == DEAD_NO)
		{
			Broadcast("BOMBDEF");

			if (TheBots != NULL)
			{
				TheBots->OnEvent(EVENT_BOMB_DEFUSED, (CBaseEntity *)m_pBombDefuser);
			}

			MESSAGE_BEGIN(MSG_SPEC, SVC_DIRECTOR);
				WRITE_BYTE(9);
				WRITE_BYTE(DRC_CMD_EVENT);
				WRITE_SHORT(ENTINDEX(m_pBombDefuser->edict()));
				WRITE_SHORT(0);
				WRITE_LONG(15 | DRC_FLAG_FINAL | DRC_FLAG_FACEPLAYER | DRC_FLAG_DRAMATIC);
			MESSAGE_END();

			UTIL_LogPrintf("\"%s<%i><%s><CT>\" triggered \"Defused_The_Bomb\"\n",
				STRING(m_pBombDefuser->pev->netname),
				GETPLAYERUSERID(m_pBombDefuser->edict()),
				GETPLAYERAUTHID(m_pBombDefuser->edict()));

			UTIL_EmitAmbientSound(ENT(pev), pev->origin, "weapons/c4_beep5.wav", 0, ATTN_NONE, SND_STOP, 0);
			EMIT_SOUND(ENT(m_pBombDefuser->pev), CHAN_WEAPON, "weapons/c4_disarmed.wav", VOL_NORM, ATTN_NORM);
			UTIL_Remove(this);

			m_bJustBlew = true;

			// release the player from being frozen
			pPlayer->ResetMaxSpeed();
			pPlayer->m_bIsDefusing = false;

			MESSAGE_BEGIN(MSG_ALL, gmsgScenarioIcon);
				WRITE_BYTE(0);
			MESSAGE_END();

			if (g_pGameRules->IsCareer() && !pPlayer->IsBot())
			{
				if (TheCareerTasks != NULL)
				{
					TheCareerTasks->HandleEvent(EVENT_BOMB_DEFUSED, pPlayer);
				}
			}

			g_pGameRules->m_bBombDefused = true;
			g_pGameRules->CheckWinConditions();

			// give the defuser credit for defusing the bomb
			m_pBombDefuser->pev->frags += 3.0f;

			MESSAGE_BEGIN(MSG_ALL, gmsgBombPickup);
			MESSAGE_END();

			g_pGameRules->m_bBombDropped = FALSE;
			m_pBombDefuser = NULL;
			m_bStartDefuse = false;
		}
		else
		{
			// if it gets here then the previouse defuser has taken off or been killed
			// release the player from being frozen
			pPlayer->ResetMaxSpeed();
			pPlayer->m_bIsDefusing = false;

			m_bStartDefuse = false;
			m_pBombDefuser = NULL;

			// tell the bots someone has aborted defusing
			if (TheBots != NULL)
			{
				TheBots->OnEvent(EVENT_BOMB_DEFUSE_ABORTED);
			}
		}
	}
}


void CGrenade::ZombieBombKnockback(Vector vecSrc, entvars_t* pevInflictor, entvars_t* pevAttacker)
{
	CBaseEntity* pEntity = NULL;
	TraceResult tr;
	float flAdjustedDamage, falloff;
	Vector vecSpot;
	float flRadius = 350.0;
	float flDamage,flMul;
	int bInWater = (UTIL_PointContents(vecSrc) == CONTENTS_WATER);
	Vector vecVelocityAdd;
	float flScale;

	vecSrc.z += 1;

	if (!pevAttacker)
		pevAttacker = pevInflictor;

	while ((pEntity = UTIL_FindEntityInSphere(pEntity, vecSrc, flRadius)) != NULL) 	
	{
		Vector vecSub = pEntity->pev->origin - vecSrc;
		if (vecSub.Length() > 250)
			continue;
		
		flDamage = (250.0 - vecSub.Length()) / 250;
		vecSub *= 1 / vecSub.Length();
		flMul = flDamage;

		if (flDamage < 0.0)
			flDamage = flMul = 0.0;

		pEntity->TakeDamage(pevInflictor, pevAttacker, 0.0, DMG_BLAST);

		if (pEntity->pev->armorvalue)
			pEntity->pev->armorvalue -= 1.0;
		else if (pEntity->pev->health)
		{
			pEntity->pev->health -= 1.0;
			if (pEntity->pev->health <= 0.0)
			{
				pEntity->Killed(pEntity->pev, 0);
			}
		}

		flScale = RANDOM_LONG(0, 10) / 10.0 + 1.5;
		flScale *= flRadius;

		if (flScale * flMul <= 420.0)
		{
			flScale = 420.0;
			flMul = 1.0;
		}

		vecVelocityAdd = vecSub * flScale * flMul;
		if (pEntity->pev->flags & FL_ONGROUND)
		{
			if (pEntity->pev->flags & FL_DUCKING)
				vecVelocityAdd *= 0.8;
		}
		else
			vecVelocityAdd *= 0.9;

		pEntity->pev->velocity += vecVelocityAdd;
		pEntity->pev->velocity.z *= flMul * 0.75;

		MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, gmsgShake, NULL, pEntity->pev);
		WRITE_SHORT((1 << 12));
		WRITE_SHORT((1 << 12) * 2);
		WRITE_SHORT((1 << 12) * 6);
		MESSAGE_END();

	}
}

void CGrenade::C4Touch(CBaseEntity *pOther)
{
	;
}

NOXREF void CGrenade::UseSatchelCharges(entvars_t *pevOwner, SATCHELCODE code)
{
	edict_t *pentFind;
	edict_t *pentOwner;

	if (!pevOwner)
		return;

	CBaseEntity *pOwner = CBaseEntity::Instance(pevOwner);

	pentOwner = pOwner->edict();

	pentFind = FIND_ENTITY_BY_CLASSNAME(NULL, "grenade");
	while (!FNullEnt(pentFind))
	{
		CBaseEntity *pEnt = Instance(pentFind);

		if (pEnt != NULL)
		{
			if ((pEnt->pev->spawnflags & SF_DETONATE) && pEnt->pev->owner == pentOwner)
			{
				if (code == SATCHEL_DETONATE)
					pEnt->Use(pOwner, pOwner, USE_ON, 0);
				else
				{
					// SATCHEL_RELEASE
					pEnt->pev->owner = NULL;
				}
			}
		}
		pentFind = FIND_ENTITY_BY_CLASSNAME(pentFind, "grenade");
	}
}

IMPLEMENT_SAVERESTORE(CGrenade, CBaseMonster);

}
