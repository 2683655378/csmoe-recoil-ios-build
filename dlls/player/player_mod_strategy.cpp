/*
player_mod_strategy.cpp - CSMoE Gameplay server : player strategy for gamemodes
Copyright (C) 2018 Moemod Hyakuya

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "client.h"
#include "monsters.h"
#include "entity_state.h"
#include "player_mod_strategy.h"
#include "gamemode/mods.h"

namespace sv {

void CPlayerModStrategy_Default::CheckBuyZone()
{
	if (g_pGameRules->m_bMapHasBuyZone)
		return;
	CBasePlayer *player = m_pPlayer;

	const char *pszSpawnClass = nullptr;

	if (player->m_iTeam == TERRORIST)
		pszSpawnClass = "info_player_deathmatch";

	else if (player->m_iTeam == CT)
		pszSpawnClass = "info_player_start";

	if (pszSpawnClass != nullptr)
	{
		CBaseEntity *pSpot = nullptr;
		while ((pSpot = UTIL_FindEntityByClassname(pSpot, pszSpawnClass)) != nullptr)
		{
			if ((pSpot->pev->origin - player->pev->origin).Length() < 200.0f)
				player->m_signals.Signal(SIGNAL_BUY);
		}
	}
}

bool CPlayerModStrategy_Default::CanPlayerBuy(bool display)
{
	CBasePlayer *player = m_pPlayer;

	// is the player alive?
	if (player->pev->deadflag != DEAD_NO)
	{
		return false;
	}

	// is the player in a buy zone?
	if (!(player->m_signals.GetState() & SIGNAL_BUY))
	{
		return false;
	}

	int buyTime = (int)(CVAR_GET_FLOAT("mp_buytime") * 60.0f);

	if (buyTime < MIN_BUY_TIME)
	{
		buyTime = MIN_BUY_TIME;
		CVAR_SET_FLOAT("mp_buytime", (MIN_BUY_TIME / 60.0f));
	}

	if (gpGlobals->time - g_pGameRules->m_fRoundCount > buyTime * 1s)
	{
		if (display)
		{
			ClientPrint(player->pev, HUD_PRINTCENTER, "#Cant_buy", UTIL_dtos1(buyTime));
		}

		return false;
	}

	if (player->m_bIsVIP)
	{
		if (display)
		{
			ClientPrint(player->pev, HUD_PRINTCENTER, "#VIP_cant_buy");
		}

		return false;
	}

	if (g_pGameRules->m_bCTCantBuy && player->m_iTeam == CT)
	{
		if (display)
		{
			ClientPrint(player->pev, HUD_PRINTCENTER, "#CT_cant_buy");
		}

		return false;
	}

	if (g_pGameRules->m_bTCantBuy && player->m_iTeam == TERRORIST)
	{
		if (display)
		{
			ClientPrint(player->pev, HUD_PRINTCENTER, "#Terrorist_cant_buy");
		}

		return false;
	}

	return true;
}

void CPlayerModStrategy_Default::Pain(int m_LastHitGroup, bool HasArmour)
{
	auto temp = RANDOM_LONG(0, 2);

	if (m_LastHitGroup == HITGROUP_HEAD)
	{
		if (m_pPlayer->m_iKevlar == ARMOR_TYPE_HELMET)
		{
			EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/bhit_helmet-1.wav", VOL_NORM, ATTN_NORM);
			return;
		}

		switch (temp)
		{
		case 0: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/headshot1.wav", VOL_NORM, ATTN_NORM); break;
		case 1: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/headshot2.wav", VOL_NORM, ATTN_NORM); break;
		default: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/headshot3.wav", VOL_NORM, ATTN_NORM); break;
		}
	}
	else
	{
		if (m_LastHitGroup != HITGROUP_LEFTLEG && m_LastHitGroup != HITGROUP_RIGHTLEG)
		{
			if (HasArmour)
			{
				EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/bhit_kevlar-1.wav", VOL_NORM, ATTN_NORM);
				return;
			}
		}

		switch (temp)
		{
		case 0: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/bhit_flesh-1.wav", VOL_NORM, ATTN_NORM); break;
		case 1: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/bhit_flesh-2.wav", VOL_NORM, ATTN_NORM); break;
		default: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/bhit_flesh-3.wav", VOL_NORM, ATTN_NORM); break;
		}
	}
}

void CPlayerModStrategy_Default::DeathSound()
{
	//if csgo_mode_enabled
	if ((int)CVAR_GET_FLOAT("mp_csgospecialeffect"))
	{
		if (m_pPlayer->m_LastHitGroup == HITGROUP_HEAD)
		{
			EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/csgo_headshot.wav", VOL_NORM, ATTN_NORM);
		}
	}
	else
	{
		// temporarily using pain sounds for death sounds
		switch (RANDOM_LONG(1, 4))
		{
		case 1: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/die1.wav", VOL_NORM, ATTN_NORM); break;
		case 2: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/die2.wav", VOL_NORM, ATTN_NORM); break;
		case 3: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/die3.wav", VOL_NORM, ATTN_NORM); break;
		case 4: EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_VOICE, "player/death6.wav", VOL_NORM, ATTN_NORM); break;
		default:break;
		}
	}
}

struct LoadoutAmmoInfo
{
	const char *weapon;
	const char *ammo;
	int count;
	int maxAmmo;
};

static const LoadoutAmmoInfo g_LoadoutAmmo[] =
{
	{ "weapon_m4a1",      "556nato",   90,  MAX_AMMO_556NATO },
	{ "weapon_awp",       "338magnum", 30,  MAX_AMMO_338MAGNUM },
	{ "weapon_deagle",    "50ae",      35,  MAX_AMMO_50AE },
};

static void GiveLoadoutAmmo( CBasePlayer *pPlayer, const char *weapon )
{
	if( !weapon || !weapon[0] )
		return;

	for( int i = 0; i < (int)( sizeof( g_LoadoutAmmo ) / sizeof( g_LoadoutAmmo[0] ) ); i++ )
	{
		if( !Q_stricmp( weapon, g_LoadoutAmmo[i].weapon ) )
		{
			pPlayer->GiveAmmo( g_LoadoutAmmo[i].count, g_LoadoutAmmo[i].ammo, g_LoadoutAmmo[i].maxAmmo );
			return;
		}
	}
}

// 官方出厂配置：仓库整包没配东西时兜底，避免出生只有一把刀
static void GiveOfficialDefault( CBasePlayer *pPlayer )
{
	switch( pPlayer->m_iTeam )
	{
	case CT:
		pPlayer->GiveNamedItem( "weapon_knife" );
		pPlayer->GiveNamedItem( "weapon_deagle" );
		pPlayer->GiveAmmo( pPlayer->m_bIsVIP ? 12 : 24, "50ae", MAX_AMMO_50AE );
		pPlayer->m_bHasPrimary = false;
		break;
	case TERRORIST:
		pPlayer->GiveNamedItem( "weapon_knife" );
		pPlayer->GiveNamedItem( "weapon_deagle" );
		pPlayer->GiveAmmo( 35, "50ae", MAX_AMMO_50AE );
		pPlayer->m_bHasPrimary = false;
		break;
	default:
		break;
	}
}

// bot 用的随机装备池（和仓库里能选的那些一致）
#define ARRSIZE( arr ) ( int )( sizeof( arr ) / sizeof( ( arr )[0] ) )

static const char *g_BotPrimary[] =
{
	"weapon_m4a1", "weapon_awp"
};

static const char *g_BotSecondary[] =
{
	"weapon_deagle"
};

static const char *g_BotGrenade[] =
{
	"weapon_hegrenade", "weapon_flashbang", "weapon_smokegrenade"
};

// bot：随机发一套，不读玩家的仓库配置
static void GiveBotLoadout( CBasePlayer *pPlayer )
{
	pPlayer->GiveNamedItem( "weapon_knife" );

	const char *primary = g_BotPrimary[RANDOM_LONG( 0, ARRSIZE( g_BotPrimary ) - 1 )];
	const char *secondary = g_BotSecondary[RANDOM_LONG( 0, ARRSIZE( g_BotSecondary ) - 1 )];

	if( primary && primary[0] )
		pPlayer->GiveNamedItem( primary );
	if( secondary && secondary[0] )
		pPlayer->GiveNamedItem( secondary );

	pPlayer->m_bHasPrimary = ( primary && primary[0] ) ? true : false;

	GiveLoadoutAmmo( pPlayer, primary );
	GiveLoadoutAmmo( pPlayer, secondary );

	// 投掷物：随机 0~2 颗
	int nades = RANDOM_LONG( 0, 2 );
	for( int i = 0; i < nades; i++ )
		pPlayer->GiveNamedItem( g_BotGrenade[RANDOM_LONG( 0, ARRSIZE( g_BotGrenade ) - 1 )] );

	// 护甲：一半概率有甲，其中一半带盔
	int armorType = RANDOM_LONG( 0, 2 );
	if( armorType >= 1 )
		pPlayer->GiveNamedItem( "item_kevlar" );
	if( armorType >= 2 )
		pPlayer->GiveNamedItem( "item_assaultsuit" );
}

// 七个背包里有没有任何一件装备（新装 / 全清空时为 false）
static bool AnyBackpackConfigured( void )
{
	static const char *slots[] = { "primary", "secondary", "knife", "g1", "g2", "g3" };

	for( int bp = 1; bp <= 7; bp++ )
	{
		for( int i = 0; i < (int)( sizeof( slots ) / sizeof( slots[0] ) ); i++ )
		{
			char key[64];
			sprintf( key, "cl_bp%d_%s", bp, slots[i] );

			const char *v = CVAR_GET_STRING( key );
			if( v && v[0] && Q_stricmp( v, "none" ) )
				return true;
		}

		char key[64];
		sprintf( key, "cl_bp%d_armor", bp );
		const char *a = CVAR_GET_STRING( key );
		if( a && a[0] && atoi( a ) > 0 )
			return true;
	}

	return false;
}

void CPlayerModStrategy_Default::GiveDefaultItems()
{
	m_pPlayer->RemoveAllItems(FALSE);
	m_pPlayer->m_bHasPrimary = false;

	// bot 不跟玩家的仓库走，随机发一套
	if( m_pPlayer->IsBot() )
	{
		GiveBotLoadout( m_pPlayer );
		return;
	}

	// 主菜单仓库配的七个背包（cl_bp<N>_*），cl_active_backpack 决定出生用哪个
	int bp = 1;
	{
		const char *ab = CVAR_GET_STRING( "cl_active_backpack" );
		if( ab && ab[0] ) bp = atoi( ab );
		if( bp < 1 || bp > 7 ) bp = 1;
	}

	char szPrimary[64], szSecondary[64], szKnife[64], szG1[64], szG2[64], szG3[64], szArmor[64];
	sprintf( szPrimary,   "cl_bp%d_primary",   bp );
	sprintf( szSecondary, "cl_bp%d_secondary", bp );
	sprintf( szKnife,     "cl_bp%d_knife",     bp );
	sprintf( szG1,        "cl_bp%d_g1",        bp );
	sprintf( szG2,        "cl_bp%d_g2",        bp );
	sprintf( szG3,        "cl_bp%d_g3",        bp );
	sprintf( szArmor,     "cl_bp%d_armor",     bp );

	const char *primary   = CVAR_GET_STRING( szPrimary );
	const char *secondary = CVAR_GET_STRING( szSecondary );
	const char *knifeItem = CVAR_GET_STRING( szKnife );
	const char *g1        = CVAR_GET_STRING( szG1 );
	const char *g2        = CVAR_GET_STRING( szG2 );
	const char *g3        = CVAR_GET_STRING( szG3 );
	const char *armor     = CVAR_GET_STRING( szArmor );

	const bool bNoPrimary   = !primary   || !primary[0]   || !Q_stricmp( primary,   "none" );
	const bool bNoSecondary = !secondary || !secondary[0] || !Q_stricmp( secondary, "none" );

	// 只有「七个背包全都是空的」（真正的新装）才走官方出厂兜底；
	// 单个背包没配武器就什么都不给，不再凭空掏手枪出来
	if( bNoPrimary && bNoSecondary && !AnyBackpackConfigured() )
	{
		GiveOfficialDefault( m_pPlayer );
		return;
	}

	// 其余情况严格按仓库发；没配投掷物/护甲就是没有
	const char *knifeGiven = ( knifeItem && knifeItem[0] && Q_stricmp( knifeItem, "none" ) ) ? knifeItem : "weapon_knife";
	m_pPlayer->GiveNamedItem( knifeGiven );

	#define LOADOUT_GIVE( item ) \
		do { const char *it_ = ( item ); if( it_ && it_[0] && Q_stricmp( it_, "none" )) m_pPlayer->GiveNamedItem( it_ ); } while( 0 )

	LOADOUT_GIVE( primary );
	LOADOUT_GIVE( secondary );
	LOADOUT_GIVE( g1 );
	LOADOUT_GIVE( g2 );
	LOADOUT_GIVE( g3 );

	m_pPlayer->m_bHasPrimary = !bNoPrimary;

	GiveLoadoutAmmo( m_pPlayer, primary );
	GiveLoadoutAmmo( m_pPlayer, secondary );

	int armorType = armor ? atoi( armor ) : 0;

	if( armorType >= 1 )
		m_pPlayer->GiveNamedItem( "item_kevlar" );
	if( armorType >= 2 )
		m_pPlayer->GiveNamedItem( "item_assaultsuit" );

	#undef LOADOUT_GIVE
}

void CPlayerModStrategy_Default::CmdStart(usercmd_s * cmd, unsigned int random_seed)
{
	if (m_pPlayer->pev->groupinfo)
	{
		UTIL_SetGroupTrace(m_pPlayer->pev->groupinfo, GROUP_OP_AND);
	}

	m_pPlayer->random_seed = random_seed;
}

void CPlayerModStrategy_Default::UpdateClientData(int sendweapons, clientdata_s * cd, entvars_t *pevOrg)
{
	CBasePlayer *pl = m_pPlayer;
	entvars_t *pev = pl->pev;
	edict_t *ent = ENT(pev);

	cd->flags = pev->flags;
	cd->health = pev->health;
	cd->viewmodel = MODEL_INDEX(STRING(pev->viewmodel));
	cd->waterlevel = pev->waterlevel;
	cd->watertype = pev->watertype;
	cd->weapons = pev->weapons;
	cd->origin = pev->origin;
	cd->velocity = pev->velocity;
	cd->view_ofs = pev->view_ofs;
	cd->punchangle = pev->punchangle;
	cd->bInDuck = pev->bInDuck;
	cd->flTimeStepSound = pev->flTimeStepSound;
	cd->flDuckTime = pev->flDuckTime;
	cd->flSwimTime = pev->flSwimTime;
	cd->waterjumptime = (int)pev->teleport_time;

	Q_strcpy(cd->physinfo, ENGINE_GETPHYSINFO(ent));

	cd->maxspeed = pev->maxspeed;
	cd->fov = pev->fov;
	cd->weaponanim = pev->weaponanim;
	cd->pushmsec = pev->pushmsec;

	if (pevOrg)
	{
		cd->iuser1 = pevOrg->iuser1;
		cd->iuser2 = pevOrg->iuser2;
		cd->iuser3 = pevOrg->iuser3;
	}
	else
	{
		cd->iuser1 = pev->iuser1;
		cd->iuser2 = pev->iuser2;
		cd->iuser3 = pev->iuser3;
	}

	cd->fuser1 = pev->fuser1;
	cd->fuser3 = pev->fuser3;
	cd->fuser2 = pev->fuser2;

	if (sendweapons && pl != NULL)
	{
		cd->ammo_shells = pl->ammo_buckshot;
		cd->ammo_nails = pl->ammo_9mm;
		cd->ammo_cells = pl->ammo_556nato;
		cd->ammo_rockets = pl->ammo_556natobox;
		cd->vuser2.x = pl->ammo_762nato;
		cd->vuser2.y = pl->ammo_45acp;
		cd->vuser2.z = pl->ammo_50ae;
		cd->vuser3.x = pl->ammo_338mag;
		cd->vuser3.y = pl->ammo_57mm;
		cd->vuser3.z = pl->ammo_357sig;
		cd->m_flNextAttack = pl->m_flNextAttack /1s;

		int iUser3 = 0;
		if (pl->m_bCanShoot && !pl->m_bIsDefusing)
			iUser3 |= DATA_IUSER3_CANSHOOT;

		if (g_pGameRules->IsFreezePeriod())
			iUser3 |= DATA_IUSER3_FREEZETIMEOVER;
		else
			iUser3 &= ~DATA_IUSER3_FREEZETIMEOVER;

		if (pl->m_signals.GetState() & SIGNAL_BOMB)
			iUser3 |= DATA_IUSER3_INBOMBZONE;
		else
			iUser3 &= ~DATA_IUSER3_INBOMBZONE;

		if (pl->HasShield())
			iUser3 |= DATA_IUSER3_HOLDINGSHIELD;
		else
			iUser3 &= ~DATA_IUSER3_HOLDINGSHIELD;

		if (!pl->pev->iuser1 && !pevOrg)
			cd->iuser3 = iUser3;

		if (pl->m_pActiveItem != NULL)
		{
			ItemInfo II;
			Q_memset(&II, 0, sizeof(II));

			CBasePlayerWeapon *gun = dynamic_cast<CBasePlayerWeapon *>(pl->m_pActiveItem->GetWeaponPtr());

			if (gun != NULL && gun->UseDecrement() && gun->GetItemInfo(&II))
			{
				cd->m_iId = II.iId;

				if ((unsigned int)gun->m_iPrimaryAmmoType < MAX_AMMO_TYPES)
				{
					cd->vuser4.x = gun->m_iPrimaryAmmoType;
					cd->vuser4.y = pl->m_rgAmmo[gun->m_iPrimaryAmmoType];
				}
				else
				{
					cd->vuser4.x = -1.0;
					cd->vuser4.y = 0;
				}
			}
		}
	}

}

void CPlayerModStrategy_Zombie::Pain(int m_LastHitGroup, bool HasArmour)
{
	CPlayerModStrategy_Default::Pain(m_LastHitGroup, HasArmour);
}

void CPlayerModStrategy_Zombie::DeathSound()
{
	CPlayerModStrategy_Default::DeathSound();
}

float CPlayerModStrategy_Zombie::AdjustDamageTaken(entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType)
{
	// grenade damage 5x in zb mode
	if (g_pModRunning->DamageTrack() == DT_ZB && !Q_strcmp(STRING(pevInflictor->classname), "grenade"))
	{
		if (bitsDamageType & DMG_EXPLOSION)
		{
			if (m_pPlayer->m_bIsZombie)
				flDamage *= 5.0f;
			else
				flDamage *= 2.5f;
		}
	}
	return CPlayerModStrategy_Default::AdjustDamageTaken(pevInflictor, pevAttacker, flDamage, bitsDamageType);
}

void CPlayerModStrategy_Zombie::GiveDefaultItems()
{
	if (!m_pPlayer->m_bIsZombie)
		return CPlayerModStrategy_Default::GiveDefaultItems();
	
	m_pPlayer->RemoveAllItems(FALSE);
	m_pPlayer->m_bHasPrimary = false;

	m_pPlayer->GiveNamedItem("weapon_zombibomb");
	m_pPlayer->GiveNamedItem("knife_zombi");
	

	if (!(m_pPlayer->m_flDisplayHistory & DHF_NIGHTVISION))
	{
		m_pPlayer->HintMessage("#Hint_use_nightvision");
		m_pPlayer->m_flDisplayHistory |= DHF_NIGHTVISION;
	}
	EMIT_SOUND(ENT(m_pPlayer->pev), CHAN_ITEM, "items/equip_nvg.wav", VOL_NORM, ATTN_NORM);
	m_pPlayer->m_bHasNightVision = true;
	SendItemStatus(m_pPlayer);
	
}

}
