#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "weapons.h"
#include "weapons_precache.h"

#include "cbase/cbase_memory.h"



// called by worldspawn

namespace sv {

template<class T>
void W_PrecacheOther()
{
	auto pEntity = CreateClassPtr<T>();
	if (!pEntity)
	{
		ALERT(at_console, "NULL Ent (%s) in UTIL_PrecacheOther\n", typeid(T).name());
		return;
	}

	pEntity->Precache();

	REMOVE_ENTITY(pEntity->edict());
}

template<class T>
void PrecacheOtherWeapon()
{
	auto pEntity = CreateClassPtr<T>();
	if (!pEntity)
	{
		ALERT(at_console, "NULL Ent (%s) in UTIL_PrecacheOther\n", typeid(T).name());
		return;
	}

	pEntity->Precache();

	if (pEntity != NULL)
	{
		ItemInfo II;
		Q_memset(&II, 0, sizeof(II));

		pEntity->Precache();
		if (((CBasePlayerItem *)pEntity)->GetItemInfo(&II))
		{
			CBasePlayerItem::ItemInfoArray[ II.iId ] = II;

			if (II.pszAmmo1 != NULL && *II.pszAmmo1 != '\0')
			{
				AddAmmoNameToAmmoRegistry(II.pszAmmo1);
			}

			if (II.pszAmmo2 != NULL && *II.pszAmmo2 != '\0')
			{
				AddAmmoNameToAmmoRegistry(II.pszAmmo2);
			}
		}
	}

	REMOVE_ENTITY(pEntity->edict());
}

void W_Precache()
{
	Q_memset(CBasePlayerItem::ItemInfoArray, 0, ARRAYSIZE(CBasePlayerItem::ItemInfoArray));
	Q_memset(CBasePlayerItem::AmmoInfoArray, 0, ARRAYSIZE(CBasePlayerItem::AmmoInfoArray));
	giAmmoIndex = 0;

	// custom items...

	// common world objects
	UTIL_PrecacheOther("item_suit");
	UTIL_PrecacheOther("item_battery");
	UTIL_PrecacheOther("item_antidote");
	UTIL_PrecacheOther("item_security");
	UTIL_PrecacheOther("item_longjump");
	UTIL_PrecacheOther("item_kevlar");
	UTIL_PrecacheOther("item_assaultsuit");
	UTIL_PrecacheOther("item_thighpack");

	// awp magnum
	UTIL_PrecacheOtherWeapon("weapon_awp");
	UTIL_PrecacheOther("ammo_338magnum");


	// m249

	UTIL_PrecacheOtherWeapon("weapon_m4a1");
	UTIL_PrecacheOther("ammo_556nato");

	// shotgun



	// deagle
	UTIL_PrecacheOtherWeapon("weapon_deagle");
	UTIL_PrecacheOther("ammo_50ae");

	// p228

	// knife
	UTIL_PrecacheOtherWeapon("weapon_knife");


	UTIL_PrecacheOtherWeapon("weapon_flashbang");
	UTIL_PrecacheOtherWeapon("weapon_hegrenade");
	UTIL_PrecacheOtherWeapon("weapon_smokegrenade");
	UTIL_PrecacheOtherWeapon("weapon_c4");

	UTIL_PrecacheOtherWeapon("knife_zombi");
	UTIL_PrecacheOtherWeapon("weapon_zombibomb");

	if (g_pGameRules->IsDeathmatch())
	{
		// container for dropped deathmatch weapons
		UTIL_PrecacheOther("weaponbox");
	}

	g_sModelIndexFireball = PRECACHE_MODEL("sprites/zerogxplode.spr");	// fireball
	g_sModelIndexWExplosion = PRECACHE_MODEL("sprites/WXplo1.spr");		// underwater fireball
	g_sModelIndexSmoke = PRECACHE_MODEL("sprites/steam1.spr");		// smoke
	g_sModelIndexBubbles = PRECACHE_MODEL("sprites/bubble.spr");		// bubbles
	g_sModelIndexBloodSpray = PRECACHE_MODEL("sprites/bloodspray.spr");	// initial blood
	g_sModelIndexBloodDrop = PRECACHE_MODEL("sprites/blood.spr");		// splattered blood

	g_sModelIndexSmokePuff = PRECACHE_MODEL("sprites/smokepuff.spr");
	g_sModelIndexFireball2 = PRECACHE_MODEL("sprites/eexplo.spr");
	g_sModelIndexFireball3 = PRECACHE_MODEL("sprites/fexplo.spr");
	g_sModelIndexFireball4 = PRECACHE_MODEL("sprites/fexplo1.spr");
	g_sModelIndexRadio = PRECACHE_MODEL("sprites/radio.spr");
	g_sModelIndexZombiebomb_exp = PRECACHE_MODEL("sprites/zombiebomb_exp.spr");

	g_sModelIndexCTGhost = PRECACHE_MODEL("sprites/b-tele1.spr");
	g_sModelIndexTGhost = PRECACHE_MODEL("sprites/c-tele1.spr");
	g_sModelIndexC4Glow = PRECACHE_MODEL("sprites/ledglow.spr");

	g_sModelIndexLaser = PRECACHE_MODEL((char*)g_pModelNameLaser);
	g_sModelIndexLaserDot = PRECACHE_MODEL("sprites/laserdot.spr");

	// used by explosions
	PRECACHE_MODEL("models/grenade.mdl");
	PRECACHE_MODEL("sprites/explode1.spr");

	PRECACHE_SOUND("weapons/debris1.wav");		// explosion aftermaths
	PRECACHE_SOUND("weapons/debris2.wav");		// explosion aftermaths
	PRECACHE_SOUND("weapons/debris3.wav");		// explosion aftermaths

	PRECACHE_SOUND("weapons/grenade_hit1.wav");	// grenade
	PRECACHE_SOUND("weapons/grenade_hit2.wav");	// grenade
	PRECACHE_SOUND("weapons/grenade_hit3.wav");	// grenade
	PRECACHE_SOUND("zombi/zombi_bomb_exp.wav");	// grenade

	PRECACHE_SOUND("weapons/bullet_hit1.wav");	// hit by bullet
	PRECACHE_SOUND("weapons/bullet_hit2.wav");	// hit by bullet

	PRECACHE_SOUND("items/weapondrop1.wav");	// weapon falls to the ground
	PRECACHE_SOUND("weapons/generic_reload.wav");

	// ACE 音效（客户端 HUD PlaySound 播放需服务端 precache 注册；文件放设备端 csmoe/sound/cf/）
	PRECACHE_SOUND("cf/UI_Ace_Inform.wav");		// 升到第一名（主 ACE）
	PRECACHE_SOUND("cf/UI_Ace_Inform_Gray.wav");	// 掉到第二名（副 ACE）

	// CF 人物喊话：和 UI_Ace_Inform 一样先在前端注册成声音资源（事件音），
	// 客户端播的时候直接命中已注册的音，不再临时按路径读盘。
	// 文件不存在就跳过，避免 precache 报错。
	{
		static const char *sCfVoiceFiles[] =
		{
			"Fireinthehole_Grenade_GR.wav", "Fireinthehole_grenade_BL.wav",
			"Fireinthehole_Flashbang_GR.wav", "Fireinthehole_Flashbang_BL.wav",
			"Fireinthehole_Smoke_GR.wav", "Fireinthehole_smoke_BL.wav",
			"Round_End_Win_GR.wav", "Round_End_Win_BL.wav",
			"Round_End_Lose_GR.wav", "Round_End_Lose_BL.wav",
			"Round_End_Draw_GR.wav", "Round_End_Draw_BL.wav",
			"Round_End_Defuse_GR.wav", "Round_End_Defuse_BL.wav",
			"Bomb_Plant_GR.wav", "Bomb_plant_BL_A_1.wav",
			"Die_HighDamage_GR.wav", "Die_HighDamage_BL.wav",
			"Die_LowDamage_GR.wav", "Die_LowDamage_BL.wav",
			"Grenadekill_GR.wav", "Grenadekill_BL.wav",
			"Knifekill_GR.wav", "Knifekill_BL.wav",
			"Headshot_GR.wav", "Headshot_BL.wav",
			"MultiKill_1_GR.wav", "MultiKill_1_BL.wav",
			"MultiKill_2_GR.wav", "MultiKill_2_BL.wav",
			"MultiKill_3_GR.wav", "MultiKill_3_BL.wav",
			"MultiKill_4_GR.wav", "MultiKill_4_BL.wav",
			"MultiKill_5_GR.wav", "MultiKill_5_BL.wav",
			"MultiKill_6_GR.wav", "MultiKill_6_BL.wav",
			"MultiKill_7_GR.wav", "MultiKill_7_BL.wav",
			"MultiKill_8_GR.wav", "MultiKill_8_BL.wav",
		};

		char szRealPath[128];
		char szSoundName[128];

		for( int i = 0; i < (int)( sizeof( sCfVoiceFiles ) / sizeof( sCfVoiceFiles[0] )); i++ )
		{
			// 男声
			snprintf( szRealPath, sizeof( szRealPath ), "sound/cf/male/MSG/%s", sCfVoiceFiles[i] );

			if( GET_FILE_SIZE( szRealPath ) > 0 )
			{
				snprintf( szSoundName, sizeof( szSoundName ), "cf/male/MSG/%s", sCfVoiceFiles[i] );
				PRECACHE_SOUND( szSoundName );
			}

			// 女声
			snprintf( szRealPath, sizeof( szRealPath ), "sound/cf/female/MSG/%s", sCfVoiceFiles[i] );

			if( GET_FILE_SIZE( szRealPath ) > 0 )
			{
				snprintf( szSoundName, sizeof( szSoundName ), "cf/female/MSG/%s", sCfVoiceFiles[i] );
				PRECACHE_SOUND( szSoundName );
			}
		}

		// firstkill 通用音（平铺在 cf/ 下）
		if( GET_FILE_SIZE( "sound/cf/firstkill.wav" ) > 0 )
			PRECACHE_SOUND( "cf/firstkill.wav" );
	}

}

}
