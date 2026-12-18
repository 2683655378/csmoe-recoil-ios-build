/*
ev_cs16.cpp
Copyright (C) 2020 Moemod Haoyuan

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "events.h"

#include "pm_defs.h"
#include "pm_materials.h"

#include "pm_shared.h"

#include "r_efx.h"
#include "triangleapi.h"
#include "event_args.h"
#include "in_defs.h"

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>

#include "r_studioint.h"
#include "com_model.h"

#include <assert.h>

extern float g_flRoundTime;


namespace cl {

// 火花模型显示时长，控制台 cl_spark_life 实时可调（秒，0.01~5）
static float EV_CS16_SparkModelLife( void )
{
	static cvar_t *s_pCvar = NULL;

	if ( !s_pCvar )
		s_pCvar = gEngfuncs.pfnRegisterVariable( "cl_spark_life", "0.5", FCVAR_ARCHIVE );

	if ( !s_pCvar )
		return 0.5f;

	float flLife = s_pCvar->value;

	if ( flLife < 0.01f )
		flLife = 0.01f;

	if ( flLife > 5.0f )
		flLife = 5.0f;

	return flLife;
}

static void EV_CS16_SpawnHitModel( const Vector &vecOrigin, const Vector &vecNormal );

// play a strike sound based on the texture that was hit by the attack traceline.  VecSrc/VecEnd are the
// original traceline endpoints used by the attacker, iBulletType is the type of bullet that hit the texture.
// returns volume of strike instrument (crowbar) to play
void EV_HLDM_NewExplode( float x, float y, float z, float ScaleExplode1 )
{

	int  iNewExplode = gEngfuncs.pEventAPI->EV_FindModelIndex ("sprites/dexplo.spr");
	TEMPENTITY *pTemp = gEngfuncs.pEfxAPI->R_TempSprite( Vector( x, y, z + 5 ),
														 Vector( 0, 0, 0 ),
														 ScaleExplode1, iNewExplode, kRenderTransAdd, kRenderFxNone, 1.0, 0.5, FTENT_SPRANIMATE | FTENT_FADEOUT | FTENT_COLLIDEKILL );

	if(pTemp)
	{
		pTemp->fadeSpeed = 90.0;
		pTemp->entity.curstate.framerate = 37.0;
		pTemp->entity.curstate.renderamt = 155;
		pTemp->entity.curstate.rendercolor.r = 255;
		pTemp->entity.curstate.rendercolor.g = 255;
		pTemp->entity.curstate.rendercolor.b = 255;
	}

	iNewExplode = gEngfuncs.pEventAPI->EV_FindModelIndex ("sprites/fexplo.spr");
	pTemp = gEngfuncs.pEfxAPI->R_TempSprite( Vector( x, y, z + 10),
											 Vector( 0, 0, 0 ),
											 ScaleExplode1, iNewExplode, kRenderTransAdd, kRenderFxNone, 1.0, 0.5, FTENT_SPRANIMATE | FTENT_FADEOUT | FTENT_COLLIDEKILL );

	if(pTemp)
	{
		pTemp->fadeSpeed = 90.0;
		pTemp->entity.curstate.framerate = 35.0;
		pTemp->entity.curstate.renderamt = 150;
		pTemp->entity.curstate.rendercolor.r = 255;
		pTemp->entity.curstate.rendercolor.g = 255;
		pTemp->entity.curstate.rendercolor.b = 255;
		pTemp->entity.angles = Vector( 90, 0, 0 );
	}

	for( int i = 1; i <= 10; i++ )
	{
		int  iSmokeSprite = gEngfuncs.pEventAPI->EV_FindModelIndex ("sprites/smoke.spr");
		TEMPENTITY *pTemp = gEngfuncs.pEfxAPI->R_TempSprite( Vector( x, y, z ),
															 Vector( (int)Com_RandomLong( -100, 100 ), (int)Com_RandomLong( -100, 100 ), (int)Com_RandomLong( -100, 100 ) ),
															 5, iSmokeSprite, kRenderTransAlpha, kRenderFxNone, 1.0, 0.5, FTENT_FADEOUT | FTENT_PERSIST );

		if(pTemp)
		{
			pTemp->fadeSpeed = 0.6;
			pTemp->entity.curstate.framerate = 1;
			pTemp->entity.curstate.renderamt = 255;
			int Color = Com_RandomLong( 0, 140 );
			pTemp->entity.curstate.rendercolor.r = Color;
			pTemp->entity.curstate.rendercolor.g = Color;
			pTemp->entity.curstate.rendercolor.b = Color;
		}
	}

}

// surface material of a trace, sound playback not involved, used by the
// client side penetration loop to decide whether the bullet stops on metal
static char EV_CS16_TraceTextureType( pmtrace_t *ptr, float *vecSrc, float *vecEnd )
{
	int entity;
	char *pTextureName;
	char texname[ 64 ];
	char szbuffer[ 64 ];

	entity = gEngfuncs.pEventAPI->EV_IndexFromTrace( ptr );

	if ( entity >= 1 && entity <= gEngfuncs.GetMaxClients() )
		return CHAR_TEX_FLESH;

	if ( entity != 0 )
		return 0;

	pTextureName = (char *)gEngfuncs.pEventAPI->EV_TraceTexture( ptr->ent, vecSrc, vecEnd );
	if ( !pTextureName )
		return 0;

	strncpy( texname, pTextureName, sizeof( texname ) );
	texname[sizeof( texname ) - 1] = 0;
	pTextureName = texname;

	if ( *pTextureName == '-' || *pTextureName == '+' )
		pTextureName += 2;

	if ( *pTextureName == '{' || *pTextureName == '!' || *pTextureName == '~' || *pTextureName == ' ' )
		pTextureName++;

	strncpy( szbuffer, pTextureName, sizeof( szbuffer ) );
	szbuffer[CBTEXTURENAMEMAX - 1] = 0;

	return PM_FindTextureType( szbuffer );
}

char EV_HLDM_PlayTextureSound( int idx, pmtrace_t *ptr, float *vecSrc, float *vecEnd, int iBulletType )
{
	// hit the world, try to play sound based on texture material type
	char chTextureType = CHAR_TEX_CONCRETE;
	float fvol;
	const char *rgsz[4];
	int cnt;
	float fattn = ATTN_NORM;
	int entity;
	char *pTextureName;
	char texname[ 64 ];
	char szbuffer[ 64 ];

	entity = gEngfuncs.pEventAPI->EV_IndexFromTrace( ptr );

	// FIXME check if playtexture sounds movevar is set
	//

	chTextureType = 0;

	// Player
	if ( entity >= 1 && entity <= gEngfuncs.GetMaxClients() )
	{
		// hit body
		chTextureType = CHAR_TEX_FLESH;
	}
	else if ( entity == 0 )
	{
		// get texture from entity or world (world is ent(0))
		pTextureName = (char *)gEngfuncs.pEventAPI->EV_TraceTexture( ptr->ent, vecSrc, vecEnd );

		if ( pTextureName )
		{
			strncpy( texname, pTextureName, sizeof( texname ) );
			pTextureName = texname;

			// strip leading '-0' or '+0~' or '{' or '!'
			if (*pTextureName == '-' || *pTextureName == '+')
			{
				pTextureName += 2;
			}

			if (*pTextureName == '{' || *pTextureName == '!' || *pTextureName == '~' || *pTextureName == ' ')
			{
				pTextureName++;
			}

			// '}}'
			strncpy( szbuffer, pTextureName, sizeof(szbuffer) );
			szbuffer[ CBTEXTURENAMEMAX - 1 ] = 0;

			// get texture type
			chTextureType = PM_FindTextureType( szbuffer );

		}
	}

	switch (chTextureType)
	{
	default:
	case CHAR_TEX_CONCRETE:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_TREE1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_TREE2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_TREE3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_METAL:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_METAL1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_METAL2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_METAL3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_DIRT:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_DIRT1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_DIRT2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_DIRT3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_VENT:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_METAL1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_METAL2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_METAL3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_GRATE:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_METAL1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_METAL2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_METAL3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_TILE:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_STONE1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_STONE2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_STONE3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_SLOSH:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_WATER1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_WATER2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_WATER3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_SNOW:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_SNOW1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_SNOW2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_SNOW3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_WOOD:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_DIRT1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_DIRT2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_DIRT3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_GLASS:
	case CHAR_TEX_COMPUTER:
	{
		fvol = 1.0;
		rgsz[0] = "player/GUNHIT/G_HIT_STONE1.wav";
		rgsz[1] = "player/GUNHIT/G_HIT_STONE2.wav";
		rgsz[2] = "player/GUNHIT/G_HIT_STONE3.wav";
		cnt = 3;
		break;
	}
	case CHAR_TEX_FLESH:
	{
		fvol = 1.0;
		rgsz[0] = "weapons/bullet_hit1.wav";
		rgsz[1] = "weapons/bullet_hit2.wav";
		fattn = 1.0;
		cnt = 2;
		break;
	}
	}

	// play material hit sound
	gEngfuncs.pEventAPI->EV_PlaySound( 0, ptr->endpos, CHAN_STATIC, rgsz[Com_RandomLong(0,cnt-1)], fvol, fattn, 0, 96 + Com_RandomLong(0,0xf) );

	return chTextureType;
}

// a decal name is only usable when its tga is present in materials/decals;
// the engine registers every tga it found at startup and returns 0 for an
// unknown name, so this is a plain file check without touching the disk per shot
static bool EV_HLDM_HasDecal( const char *pszName )
{
	if ( !pszName || !pszName[0] )
		return false;

	return gEngfuncs.pEfxAPI->Draw_DecalIndexFromName( (char *)pszName ) != 0;
}

char *EV_HLDM_DamageDecal( physent_t *pe, char chTextureType )
{
	static char decalname[ 32 ];
	int idx;
	const char *pszSet = NULL;

	if ( pe->classnumber == 1 )
	{
		idx = Com_RandomLong( 0, 2 );
		sprintf( decalname, "{break%i", idx + 1 );
	}
	else if ( pe->rendermode != kRenderNormal )
	{
		sprintf( decalname, "{bproof1" );
	}
	else
	{
		// bullet holes are split by surface material, two variants per set
		switch ( chTextureType )
		{
			case CHAR_TEX_CONCRETE:
				pszSet = "concrete";
				break;

			case CHAR_TEX_METAL:
			case CHAR_TEX_VENT:
			case CHAR_TEX_GRATE:
				pszSet = "metal";
				break;

			case CHAR_TEX_WOOD:
				pszSet = "wood";
				break;

			case CHAR_TEX_DIRT:
				pszSet = "dirt";
				break;

			case CHAR_TEX_TILE:
				pszSet = "tile";
				break;

			case CHAR_TEX_SNOW:
				pszSet = "snow";
				break;

			case CHAR_TEX_GLASS:
				pszSet = "glass";
				break;

			case CHAR_TEX_COMPUTER:
				pszSet = "comp";
				break;

			default:
				pszSet = NULL;
				break;
		}

		idx = Com_RandomLong( 0, 1 );
		if ( pszSet )
		{
			sprintf( decalname, "{shot%s%i", pszSet, idx + 1 );

			// material tga not installed on this device: use the default hole
			if ( !EV_HLDM_HasDecal( decalname ))
				sprintf( decalname, "{shot%i", idx + 1 );
		}
		else
		{
			sprintf( decalname, "{shot%i", idx + 1 );
		}

		// not even the default tga is available, skip the decal entirely
		if ( !EV_HLDM_HasDecal( decalname ))
			decalname[0] = 0;
	}
	return decalname;
}

void EV_HLDM_GunshotDecalTrace( pmtrace_t *pTrace, char *decalName, char chTextureType )
{
	int iRand;
	physent_t *pe;

	// 火花只给金属类表面，混凝土/木头/泥土等不出火花
	switch ( chTextureType )
	{
		case CHAR_TEX_METAL:
		case CHAR_TEX_GRATE:
		case CHAR_TEX_VENT:
		case CHAR_TEX_COMPUTER:
		{
			Vector vecOrigin( pTrace->endpos[0], pTrace->endpos[1], pTrace->endpos[2] );
			Vector vecNormal( pTrace->plane.normal[0], pTrace->plane.normal[1], pTrace->plane.normal[2] );

			EV_CS16_SpawnHitModel( vecOrigin, vecNormal );
			break;
		}

		default:
			break;
	}


	iRand = Com_RandomLong(0,0x7FFF);
	if ( iRand < (0x7fff/2) )// not every bullet makes a sound.
	{
		// 跳弹音统一走 player/GUNHIT/RICCO1~12.wav，12 选 1
		char szRicName[64];
		sprintf( szRicName, "player/GUNHIT/RICCO%d.wav", ( iRand % 12 ) + 1 );
		gEngfuncs.pEventAPI->EV_PlaySound( -1, pTrace->endpos, 0, szRicName, 1.0f, ATTN_NORM, 0, PITCH_NORM );
	}

	pe = gEngfuncs.pEventAPI->EV_GetPhysent( pTrace->ent );

	// Only decal brush models such as the world etc.
	if (  decalName && decalName[0] && pe && ( pe->solid == SOLID_BSP || pe->movetype == MOVETYPE_PUSHSTEP ) )
	{
		if ( CVAR_GET_FLOAT( "r_decals" ) )
		{
			gEngfuncs.pEfxAPI->R_DecalShoot(
						gEngfuncs.pEfxAPI->Draw_DecalIndex( gEngfuncs.pEfxAPI->Draw_DecalIndexFromName( decalName ) ),
						gEngfuncs.pEventAPI->EV_IndexFromTrace( pTrace ), 0, pTrace->endpos, 0 );

		}
	}
}

void EV_SmokeRise_Wind(tempent_s *pEntity, float frametime, float currenttime)
{
	static vec3_t velocity;
	static int iSmokeDirectionX = 1, iSmokeDirectionY = 1;	// Default = 1, not constant...
	if (pEntity->entity.curstate.frame > 7.0)
	{
		pEntity->entity.baseline.origin *= 0.97;
		pEntity->entity.baseline.origin.z += 0.7;

		if (pEntity->entity.baseline.origin.z > 70.0)
		{
			pEntity->entity.curstate.origin.z = 70.0;
		}
	}
	if (pEntity->entity.curstate.frame > 6.0)
	{
		velocity.x += 0.075;
		if (velocity.x > 5.0)
			velocity.x = 5.0;

		if (!iSmokeDirectionX)
			pEntity->entity.baseline.origin.x -= velocity.x;
		else
			pEntity->entity.baseline.origin.x += velocity.x;

		velocity.y += 0.075;
		if (velocity.y > 5.0)
			velocity.y = 5.0;

		if (!iSmokeDirectionY)
			pEntity->entity.baseline.origin.y -= velocity.y;
		else
			pEntity->entity.baseline.origin.y += velocity.y;

		if (!gEngfuncs.pfnRandomLong(0, 10))
		{
			if (velocity.y > 3.0)
			{
				velocity.y = 0.0;
				iSmokeDirectionY = 1 - iSmokeDirectionY;
			}
		}

		if (!gEngfuncs.pfnRandomLong(0, 10))
		{
			if (velocity.x > 3.0)
			{
				velocity.x = 0.0;
				iSmokeDirectionX = 1 - iSmokeDirectionX;
			}
		}
	}
}

void EV_SmokeRise_Wind_Expand(tempent_s *pEntity, float frametime, float currenttime)
{
	if (pEntity->entity.curstate.renderamt >= 75)
		pEntity->entity.curstate.renderamt -= gEngfuncs.pfnRandomLong(0, 9) == 0;
	if (pEntity->entity.curstate.scale < pEntity->entity.baseline.fuser1)
		pEntity->entity.curstate.scale *= 1.025;
}

void EV_SmokeRise(tempent_s *pEntity, float frametime, float currenttime)
{
	if (pEntity->entity.curstate.frame > 7.0)
	{
		pEntity->entity.baseline.origin *= 0.97;
		pEntity->entity.baseline.origin.z += 0.7;

		if (pEntity->entity.baseline.origin.z > 70.0)
		{
			pEntity->entity.curstate.origin.z = 70.0;
		}
	}
}

void EV_HugWalls(tempent_s *pEntity, pmtrace_t *tr)
{
	float flLength = pEntity->entity.baseline.origin.Length();

	if (flLength > 2000.0)
		flLength = 2000.0;
	vec3_t vecResult = pEntity->entity.baseline.origin.Normalize();

	pEntity->entity.baseline.origin.x = ((tr->plane.normal.x * vecResult.z - tr->plane.normal.z * vecResult.x) * tr->plane.normal.z - (tr->plane.normal.y * vecResult.z - tr->plane.normal.x * vecResult.y) * tr->plane.normal.y) * flLength * 1.5;
	pEntity->entity.baseline.origin.y = ((tr->plane.normal.y * vecResult.z - tr->plane.normal.x * vecResult.y) * tr->plane.normal.x - (tr->plane.normal.z * vecResult.y - tr->plane.normal.y * vecResult.z) * tr->plane.normal.z) * flLength * 1.5;
	pEntity->entity.baseline.origin.z = ((tr->plane.normal.z * vecResult.y - tr->plane.normal.y * vecResult.z) * tr->plane.normal.y - (tr->plane.normal.x * vecResult.z - tr->plane.normal.z * vecResult.x) * tr->plane.normal.x) * flLength * 1.5;
}

void EV_CS16Client_CreateSmoke(int type, Vector origin, Vector dir, int speed, float scale, int r, int g, int b , bool wind, Vector velocity, int framerate )
{
	TEMPENTITY *te = NULL;
	void ( *callback )( struct tempent_s *ent, float frametime, float currenttime ) = NULL;
	char path[64];

	switch( type )
	{
		case SMOKE_WALLPUFF:
			if( !gHUD.fastsprites->value )
			{
				strcpy( path, "sprites/wall_puff1.spr" );

				path[17] += Com_RandomLong(0, 3); // randomize a bit
			}
			else
			{
				strcpy( path, "sprites/fast_wallpuff1.spr" );
				te = gEngfuncs.pEfxAPI->R_DefaultSprite( origin,
														 gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/fast_wallpuff1.spr"), 30.0f );
			}
			break;
		case SMOKE_RIFLE:
			strcpy( path, "sprites/rifle_smoke1.spr" );
			path[19] += Com_RandomLong(0, 2); // randomize a bit


			break;
		case SMOKE_PISTOL:
			strcpy( path, "sprites/pistol_smoke1.spr" );
			path[20] += Com_RandomLong(0, 1);  // randomize a bit


			break;
		case SMOKE_BLACK:
			strcpy( path, "sprites/black_smoke1.spr" );
			path[19] += Com_RandomLong(0, 3); // randomize a bit


			break;
		default:
			assert(("Unknown smoketype!"));
	}

	if( wind )
		callback = EV_SmokeRise_Wind;
	else
		callback = EV_SmokeRise;


	te = gEngfuncs.pEfxAPI->R_DefaultSprite( origin, gEngfuncs.pEventAPI->EV_FindModelIndex( path ), framerate );

	if( te )
	{
		te->callback = callback;
		te->hitcallback = EV_HugWalls;
		te->flags |= FTENT_COLLIDEALL | FTENT_CLIENTCUSTOM;
		te->entity.curstate.rendermode = kRenderTransAdd;
		te->entity.curstate.rendercolor.r = r;
		te->entity.curstate.rendercolor.g = g;
		te->entity.curstate.rendercolor.b = b;
		te->entity.curstate.renderamt = Com_RandomLong( 100, 180 );
		te->entity.curstate.scale = scale;
		te->entity.baseline.origin = speed * dir;

		if( !velocity.IsNull() )
		{
			velocity.x *= 0.5;
			velocity.y *= 0.5;
			velocity.z *= 0.9;
			te->entity.baseline.origin = te->entity.baseline.origin + velocity;
		}
	}
}

void EV_HLDM_CreateSmoke(float *origin, float *dir, int speed, float scale, int r, int g, int b, int iSmokeType, float *base_velocity, bool bWind, int framerate)
{
	char model[256];
	int model_index;
	TEMPENTITY *te;
	switch (iSmokeType)
	{
		case 1:
			strcpy(model, "sprites/black_smoke1.spr");

			switch (gEngfuncs.pfnRandomLong(0, 3))
			{
				case 0:
					model[19] = '1';
					break;
				case 1:
					model[19] = '2';
					break;
				case 2:
					model[19] = '3';
					break;
				case 3:
					model[19] = '4';
					break;
			}

			model_index = gEngfuncs.pEventAPI->EV_FindModelIndex(model);

			if (gEngfuncs.pfnGetCvarFloat("fastsprites") > 1.0)
			{
				model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/fast_wallpuff1.spr");
			}

			if (!model_index)
				model_index = 293;
			break;

		case 2:
			switch (gEngfuncs.pfnRandomLong(0, 3))
			{
				case 0:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/wall_puff1.spr");
					break;
				case 1:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/wall_puff2.spr");
					break;
				case 2:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/wall_puff3.spr");
					break;
				case 3:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/wall_puff4.spr");
					break;
			}
			break;

		case 3:
			if (gEngfuncs.pfnRandomLong(0, 1))
				model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/pistol_smoke1.spr");
			else
				model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/pistol_smoke2.spr");
			break;

		case 4:
			switch (gEngfuncs.pfnRandomLong(0, 2))
			{
				case 0:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/rifle_smoke1.spr");
				case 1:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/rifle_smoke2.spr");
				case 2:
					model_index = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/rifle_smoke3.spr");
			}
			break;
	}

	te = gEngfuncs.pEfxAPI->R_DefaultSprite(origin, model_index, framerate);

	if (te)
	{
		te->flags |= FTENT_CLIENTCUSTOM | FTENT_COLLIDEWORLD;
		te->entity.curstate.scale = scale + gEngfuncs.pfnRandomFloat(0.0, scale / 2.0);

		if (iSmokeType > 1)
		{
			te->callback = bWind ? EV_SmokeRise_Wind : EV_SmokeRise;
			te->entity.curstate.rendermode = kRenderTransAdd;
			te->entity.curstate.renderamt = 150;
			te->entity.curstate.renderfx = kRenderFxFadeSlow;
		}
		else
		{
			if (gEngfuncs.pfnGetCvarFloat("fastsprites") == 1.0)
			{
				te->entity.curstate.rendermode = kRenderTransAdd;
				te->entity.curstate.renderamt = 200;
			}
			else
			{
				if (gEngfuncs.pfnGetCvarFloat("fastsprites") > 1.0)
				{
					te->entity.curstate.rendermode = kRenderNormal;
				}
				else
				{
					te->entity.curstate.rendermode = kRenderTransAlpha;
					te->entity.curstate.renderamt = 200;
				}
			}

			te->callback = EV_SmokeRise_Wind_Expand;
			te->entity.baseline.fuser1 = (iSmokeType == 1) ? 1.0 : 8.5;

			if (gEngfuncs.pfnGetCvarFloat("fastsprites") > 1.0)
				te->entity.baseline.fuser1 -= 3.0;
		}

		te->hitcallback = EV_HugWalls;
		te->entity.curstate.rendercolor.r = r;
		te->entity.curstate.rendercolor.g = g;
		te->entity.curstate.rendercolor.b = b;

		if (speed)
		{
			speed += gEngfuncs.pfnRandomLong(0, 5);
		}

		if (origin[0] != dir[0] && origin[1] != dir[1] && origin[2] != dir[2])
		{
			te->entity.origin.x = origin[0];
			te->entity.origin.y = origin[1];
			te->entity.origin.z = origin[2];

			te->entity.baseline.origin.x = dir[0] * speed;
			te->entity.baseline.origin.y = dir[1] * speed;
			te->entity.baseline.origin.z = dir[2] * speed;

			if (base_velocity)
			{
				te->entity.baseline.origin.x = dir[0] * speed + 0.9 * base_velocity[0];
				te->entity.baseline.origin.y = dir[1] * speed + 0.9 * base_velocity[1];
				te->entity.baseline.origin.z = dir[2] * speed + 0.5 * base_velocity[2];
			}
		}
	}
}

// 沿射线找第一次从空气进入水的位置（水面是 func_water，不阻挡子弹，只能靠点内容判断）
static bool EV_CS16_FindWaterEntry(const Vector &vecStart, const Vector &vecEnd, Vector &vecOut)
{
	if (gEngfuncs.PM_PointContents(const_cast<float *>(&vecStart[0]), NULL) == CONTENTS_WATER)
		return false;	// 枪口本来就在水里

	const int iSteps = 16;
	Vector vecPrev = vecStart;

	for (int i = 1; i <= iSteps; ++i)
	{
		Vector vecCur = vecStart + (vecEnd - vecStart) * ((float)i / (float)iSteps);

		if (gEngfuncs.PM_PointContents(const_cast<float *>(&vecCur[0]), NULL) == CONTENTS_WATER)
		{
			Vector vecLo = vecPrev;
			Vector vecHi = vecCur;

			for (int j = 0; j < 6; ++j)
			{
				Vector vecMid = (vecLo + vecHi) * 0.5f;

				if (gEngfuncs.PM_PointContents(const_cast<float *>(&vecMid[0]), NULL) == CONTENTS_WATER)
					vecHi = vecMid;
				else
					vecLo = vecMid;
			}

			vecOut = vecHi;
			return true;
		}

		vecPrev = vecCur;
	}

	return false;
}

// ============================================================================
// 开火命中表面的冲击特效（spr 动画，按材质区分）
//
// 配置：scripts/impact_materials.txt
//   材质字符: sprites/xxx.spr[,sprites/yyy.spr], alpha=, fps=, scale=
//             单行里可以给该材质单独覆盖 亮度/帧率/尺寸，不写就用全局值
//   材质字符同 sound/materials.txt
//   Enable / Framerate / Scale / Alpha / Chance / Life
// ============================================================================

#define IMPACT_MAX_MATS		32
#define IMPACT_MAX_PATHS	128

typedef struct
{
	char	chMat;					// 材质字符（M/C/D/W/G/T/V/P/Y/S/N/F）
	char	szPaths[IMPACT_MAX_PATHS];	// 逗号分隔的 spr 列表
	int	iAlpha;					// 该材质单独亮度 -1 = 用全局 Alpha
	float	flFramerate;				// 该材质单独帧率 -1 = 用全局 Framerate
	float	flScale;				// 该材质额外尺寸倍率 0 = 1.0
} impact_mat_t;

static impact_mat_t	s_ImpactMats[IMPACT_MAX_MATS];
static int		s_iImpactMatCount = 0;
static bool		s_bImpactCfgLoaded = false;
static bool		s_bImpactEnabled = true;
static float	s_flImpactFramerate = 20.0f;
static float	s_flImpactScale = 0.6f;
static int		s_iImpactAlpha = 200;
static float	s_flImpactChance = 1.0f;
static int	s_bImpactDoubleSided = 1;	// 平躺水花正反各放一份（避免单面剔除导致一侧看不见）
static int	s_bImpactRipple = 1;	// 玩家涉水移动是否播水波纹
static float	s_flRippleScale = 0.3f;	// 涉水波纹绝对缩放
static float	s_flRippleDistance = 48.0f;	// 每走多少距离补一个波纹
static float	s_flRippleMinSpeed = 60.0f;	// 低于这个水平速度不补
static float	s_flRippleZOffset = 0.0f;	// 波纹在水面上的额外高度偏移
static int	s_iRippleDebug = 0;		// 自检：不判水，直接在远程玩家脚下放
static int	s_bImpactWater = 1;	// 子弹入水是否播水波纹（只作用 S 水材质）
static float	s_flImpactOffset = 4.0f;	// 沿法线外推距离，避免贴图中心压在墙面上被切角
static int	s_iImpactDebug = 0;	// 1 = 每次水判定在屏幕中间打印一行诊断

static const char *EV_CS16_ImpactTrim(char *pszText)
{
	while (*pszText == ' ' || *pszText == '\t' || *pszText == '\r')
		++pszText;

	char *pEnd = pszText + strlen(pszText);

	while (pEnd > pszText && (pEnd[-1] == ' ' || pEnd[-1] == '\t' || pEnd[-1] == '\r'))
		*--pEnd = 0;

	return pszText;
}

static void EV_CS16_LoadImpactCfg(void)
{
	if (s_bImpactCfgLoaded)
		return;

	int iLength = 0;
	byte *pRaw = (byte *)gEngfuncs.COM_LoadFile("scripts/impact_materials.txt", 5, &iLength);

	// 读不到（比如在主菜单阶段被调用，mod 文件系统还没挂好）就先不置位，
	// 下次再试。原先把标志提前置位，会永久锁死成空表，特效全部静默。
	if (!pRaw)
		return;

	s_bImpactCfgLoaded = true;

	char *pBuffer = (char *)pRaw;

	char *p = pBuffer;

	while (*p)
	{
		char *pLine = p;

		while (*p && *p != '\n')
			++p;

		if (*p == '\n')
			*p++ = 0;

		char *pszLine = (char *)EV_CS16_ImpactTrim(pLine);

		if (!*pszLine || (pszLine[0] == '/' && pszLine[1] == '/'))
			continue;

		char *pColon = strchr(pszLine, ':');

		if (!pColon)
			continue;

		*pColon = 0;

		char *pszKey = (char *)EV_CS16_ImpactTrim(pszLine);
		char *pszValue = (char *)EV_CS16_ImpactTrim(pColon + 1);

		// 行尾注释
		char *pComment = strstr(pszValue, "//");

		if (pComment)
		{
			*pComment = 0;
			pszValue = (char *)EV_CS16_ImpactTrim(pszValue);
		}

		if (!*pszKey || !*pszValue)
			continue;

		char szLower[32];
		int i;

		for (i = 0; pszKey[i] && i < 31; ++i)
			szLower[i] = (char)tolower((unsigned char)pszKey[i]);

		szLower[i] = 0;

		if (!strcmp(szLower, "enable"))
		{
			s_bImpactEnabled = atoi(pszValue) != 0;
		}
		else if (!strcmp(szLower, "framerate"))
		{
			s_flImpactFramerate = (float)atof(pszValue);

			if (s_flImpactFramerate < 1.0f)
				s_flImpactFramerate = 1.0f;
		}
		else if (!strcmp(szLower, "scale"))
		{
			s_flImpactScale = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "alpha"))
		{
			s_iImpactAlpha = atoi(pszValue);

			if (s_iImpactAlpha < 0) s_iImpactAlpha = 0;
			if (s_iImpactAlpha > 255) s_iImpactAlpha = 255;
		}
		else if (!strcmp(szLower, "chance"))
		{
			s_flImpactChance = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "offset"))
		{
			s_flImpactOffset = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "doublesided"))
		{
			s_bImpactDoubleSided = atoi(pszValue) ? 1 : 0;
		}
		else if (!strcmp(szLower, "ripple"))
		{
			s_bImpactRipple = atoi(pszValue) ? 1 : 0;
		}
		else if (!strcmp(szLower, "ripplescale"))
		{
			s_flRippleScale = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "rippledistance"))
		{
			s_flRippleDistance = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "rippleminspeed"))
		{
			s_flRippleMinSpeed = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "ripplezoffset"))
		{
			s_flRippleZOffset = (float)atof(pszValue);
		}
		else if (!strcmp(szLower, "rippledebug"))
		{
			s_iRippleDebug = atoi(pszValue);
		}
		else if (!strcmp(szLower, "water"))
		{
			s_bImpactWater = atoi(pszValue) ? 1 : 0;
		}
		else if (!strcmp(szLower, "debug"))
		{
			s_iImpactDebug = atoi(pszValue) ? 1 : 0;
		}
		else if (pszKey[0] && s_iImpactMatCount < IMPACT_MAX_MATS)
		{
			impact_mat_t *pMat = &s_ImpactMats[s_iImpactMatCount++];

			pMat->chMat = (char)toupper((unsigned char)pszKey[0]);
			pMat->iAlpha = -1;
			pMat->flFramerate = -1.0f;
			pMat->flScale = 0.0f;
			pMat->szPaths[0] = 0;

			// 值里可以混写 spr 路径和该材质自己的覆盖参数：
			//   M: sprites/metal.spr, alpha=220, fps=30, scale=0.8
			char *pTok = pszValue;

			while (*pTok)
			{
				char *pNext = strchr(pTok, ',');

				if (pNext)
					*pNext++ = 0;

				char *pTrimTok = (char *)EV_CS16_ImpactTrim(pTok);

				if (*pTrimTok)
				{
					char *pEq = strchr(pTrimTok, '=');

					if (pEq)
					{
						*pEq = 0;

						char *pszPKey = (char *)EV_CS16_ImpactTrim(pTrimTok);
						char *pszPVal = (char *)EV_CS16_ImpactTrim(pEq + 1);
						char szPK[32];
						int ik;

						for (ik = 0; pszPKey[ik] && ik < 31; ++ik)
							szPK[ik] = (char)tolower((unsigned char)pszPKey[ik]);

						szPK[ik] = 0;

						if (!strcmp(szPK, "alpha"))
							pMat->iAlpha = atoi(pszPVal);
						else if (!strcmp(szPK, "fps") || !strcmp(szPK, "framerate"))
							pMat->flFramerate = (float)atof(pszPVal);
						else if (!strcmp(szPK, "scale"))
							pMat->flScale = (float)atof(pszPVal);
					}
					else
					{
						if (pMat->szPaths[0])
							strncat(pMat->szPaths, ",", IMPACT_MAX_PATHS - strlen(pMat->szPaths) - 1);

						strncat(pMat->szPaths, pTrimTok, IMPACT_MAX_PATHS - strlen(pMat->szPaths) - 1);
					}
				}

				if (!pNext)
					break;

				pTok = pNext;
			}
		}
	}

	gEngfuncs.COM_FreeFile(pBuffer);
}

// 从 "a.spr,b.spr" 里随机挑一条，返回 NULL 表示没有可用项
static const char *EV_CS16_ImpactPickPath(char *pszList)
{
	if (!pszList || !*pszList)
		return NULL;

	int iCount = 1;

	for (char *p = pszList; *p; ++p)
	{
		if (*p == ',')
			++iCount;
	}

	int iPick = Com_RandomLong(0, iCount - 1);
	char *p = pszList;

	while (*p && iPick > 0)
	{
		if (*p == ',')
			--iPick;

		++p;
	}

	char *pStart = p;

	while (*p && *p != ',')
		++p;

	*p = 0;

	return (const char *)EV_CS16_ImpactTrim(pStart);
}

// 实际创建一个 spr 临时实体（位置已算好，法线只用于朝向）
static void EV_CS16_SpawnImpactSpr(const Vector &vecPos, const Vector &vecNormal, const char *pszPath, float flScaleMul, int iAlpha, float flFramerate)
{
	int iModel = gEngfuncs.pEventAPI->EV_FindModelIndex(pszPath);

	if (iModel <= 0)
		return;

	Vector vecEfxPos = vecPos;	// R_DefaultSprite 要 float*，不能传 const Vector
	TEMPENTITY *pTemp = gEngfuncs.pEfxAPI->R_DefaultSprite(vecEfxPos, iModel, (flFramerate > 0.0f) ? flFramerate : s_flImpactFramerate);

	if (!pTemp)
		return;

	// 机关枪/冲锋枪这类 spr 都是加色混合，用 kRenderTransAdd 才亮得起来
	pTemp->entity.curstate.rendermode = kRenderTransAdd;
	pTemp->entity.curstate.renderamt = (iAlpha >= 0) ? iAlpha : s_iImpactAlpha;
	pTemp->entity.curstate.scale = s_flImpactScale * ((flScaleMul > 0.0f) ? flScaleMul : 1.0f);
	pTemp->entity.curstate.rendercolor.r = 255;
	pTemp->entity.curstate.rendercolor.g = 255;
	pTemp->entity.curstate.rendercolor.b = 255;

	// 朝向平面（waterimpact 这类 SPR_ORIENTED 用得到；FACING_UPRIGHT 会忽略）
	// HL 约定：forward[0]=cp*cy, forward[1]=cp*sy, forward[2]=-sin(pitch)
	Vector vecForward = vecNormal * -1.0f;
	float flPitch, flYaw;

	if (vecForward[0] == 0.0f && vecForward[1] == 0.0f)
	{
		flYaw = 0.0f;

		// 竖直方向：forward 朝下(-Z) → pitch 90；forward 朝上(+Z) → pitch 270
		// 之前 90/270 写反，导致平躺水花正面朝下，岸上看到背面被剔除
		flPitch = (vecForward[2] > 0.0f) ? 270.0f : 90.0f;
	}
	else
	{
		flYaw = (float)(atan2(vecForward[1], vecForward[0]) * 180.0f / M_PI);

		if (flYaw < 0.0f)
			flYaw += 360.0f;

		float flTmp = (float)sqrt(vecForward[0] * vecForward[0] + vecForward[1] * vecForward[1]);
		flPitch = (float)(atan2(-vecForward[2], flTmp) * 180.0f / M_PI);

		if (flPitch < 0.0f)
			flPitch += 360.0f;
	}

	pTemp->entity.angles[0] = flPitch;
	pTemp->entity.angles[1] = flYaw;
	pTemp->entity.angles[2] = 0.0f;
}

static void EV_CS16_ImpactSprite(const Vector &vecOrigin, const Vector &vecNormal, char chMat, float flScaleMul)
{
	EV_CS16_LoadImpactCfg();

	if (!s_bImpactEnabled)
		return;

	if (s_flImpactChance < 1.0f && gEngfuncs.pfnRandomFloat(0.0f, 1.0f) > s_flImpactChance)
		return;

	impact_mat_t *pMat = NULL;

	for (int i = 0; i < s_iImpactMatCount; ++i)
	{
		if (s_ImpactMats[i].chMat == (char)toupper((unsigned char)chMat))
		{
			pMat = &s_ImpactMats[i];
			break;
		}
	}

	if (!pMat)
		return;

	char szList[IMPACT_MAX_PATHS];
	strncpy(szList, pMat->szPaths, IMPACT_MAX_PATHS - 1);
	szList[IMPACT_MAX_PATHS - 1] = 0;

	const char *pszPath = EV_CS16_ImpactPickPath(szList);

	if (!pszPath || !*pszPath)
		return;

	// 沿法线往外推一点，避免 spr 中心压在墙面上被切掉一角
	// 水面是水平面，往上推只会让水花生在空气里，所以 S 材质不外推
	float flOffset = s_flImpactOffset;

	if ((char)toupper((unsigned char)chMat) == CHAR_TEX_SLOSH)
		flOffset = 0.0f;

	Vector vecPos = vecOrigin + vecNormal * flOffset;
	int iAlpha = (pMat->iAlpha >= 0) ? pMat->iAlpha : s_iImpactAlpha;
	float flFramerate = (pMat->flFramerate > 0.0f) ? pMat->flFramerate : s_flImpactFramerate;
	float flScale = flScaleMul * ((pMat->flScale > 0.0f) ? pMat->flScale : 1.0f);

	EV_CS16_SpawnImpactSpr(vecPos, vecNormal, pszPath, flScale, iAlpha, flFramerate);

	// 平躺的水花正反各放一份：从岸上和从水下都能看到，不受单面剔除影响
	if (s_bImpactDoubleSided && (char)toupper((unsigned char)chMat) == CHAR_TEX_SLOSH)
	{
		Vector vecFlip = vecNormal * -1.0f;
		EV_CS16_SpawnImpactSpr(vecPos, vecFlip, pszPath, flScale, iAlpha, flFramerate);
	}
}

// 金属命中火花：3d 模型贴在墙面。走引擎的 static temp model，
// 出生时就没有重力/碰撞/自转标志，所以整段寿命内都不会掉落或滑动；
// 模型缺失时退回旧的粒子火花
static void EV_CS16_SpawnHitModel( const Vector &vecOrigin, const Vector &vecNormal )
{
	int iModel = gEngfuncs.pEventAPI->EV_FindModelIndex( "models/GUNSHOT3.mdl" );

	if ( !iModel )
	{
		vec3_t vecPos;

		vecOrigin.CopyToArray( vecPos );
		gEngfuncs.pEfxAPI->R_BulletImpactParticles( vecPos );
		

		return;
	}

	Vector vecPos = vecOrigin + vecNormal * 1.0f;
	Vector vecAngles;

	if ( vecNormal[2] > 0.7f )
		vecAngles = Vector( 90.0f, 0.0f, 0.0f );     // 地面：平躺
	else if ( vecNormal[2] < -0.7f )
		vecAngles = Vector( -90.0f, 0.0f, 0.0f );    // 天花板
	else
		vecAngles = Vector( (float)( -asin( vecNormal[2] ) * 180.0 / M_PI ),
							(float)( atan2( vecNormal[1], vecNormal[0] ) * 180.0 / M_PI ),
							0.0f );

	float pos[3], ang[3];

	vecPos.CopyToArray( pos );
	vecAngles.CopyToArray( ang );

	TEMPENTITY *pTemp = gEngfuncs.pEfxAPI->R_TempModelStatic( pos, ang, EV_CS16_SparkModelLife(), iModel );

	if ( !pTemp )
		return;

	pTemp->entity.curstate.rendermode = kRenderTransAdd;
	pTemp->entity.curstate.renderamt = 255;
	pTemp->entity.curstate.scale = 1.0f;
}

void EV_HLDM_DecalGunshot(pmtrace_t *pTrace, int iBulletType, float scale, int r, int g, int b, bool bStreakSplash, char cTextureType)
{
	int iColorIndex;
	char *decalname;

	physent_t *pe = gEngfuncs.pEventAPI->EV_GetPhysent(pTrace->ent);

	if (pe && pe->solid == SOLID_BSP)
	{
		if (bStreakSplash)
		{
			int iStreakCount = gEngfuncs.pfnRandomLong(15, 30);

			switch (iBulletType)
			{
				default:
					iColorIndex = 30;
					break;
			}

			gEngfuncs.pEfxAPI->R_StreakSplash(pTrace->endpos, gEngfuncs.pfnRandomFloat(4.0, 10.0) * pTrace->plane.normal, iColorIndex, iStreakCount, gEngfuncs.pfnRandomFloat(4.0, 10.0) * pTrace->plane.normal[2], -75, 75);
		}

		switch (iBulletType)
		{
			default:
				decalname = EV_HLDM_DamageDecal(pe, cTextureType);
				break;
		}

		EV_HLDM_GunshotDecalTrace(pTrace, decalname, cTextureType);
		EV_CS16_ImpactSprite(pTrace->endpos, pTrace->plane.normal, cTextureType, scale);
		EV_HLDM_CreateSmoke(pTrace->endpos + pTrace->plane.normal * 5.0, pTrace->plane.normal, 25, scale, r, g, b, 2, NULL, true, 35);
		//EV_CS16Client_CreateSmoke( SMOKE_WALLPUFF, pTrace->endpos, pTrace->plane.normal, 25, 0.5, r, g, b, true );
	}
}

/*
============
EV_DescribeBulletTypeParameters

Sets iPenetrationPower and flPenetrationDistance.
If iBulletType is unknown, calls assert() and sets these two vars to 0
============
*/
void EV_DescribeBulletTypeParameters(int iBulletType, int &iPenetrationPower, float &flPenetrationDistance)
{
	switch (iBulletType)
	{
	case BULLET_PLAYER_9MM:
	{
		iPenetrationPower = 21;
		flPenetrationDistance = 800;
		break;
	}

	case BULLET_PLAYER_45ACP:
	{
		iPenetrationPower = 15;
		flPenetrationDistance = 500;
		break;
	}

	case BULLET_PLAYER_50AE:
	{
		iPenetrationPower = 30;
		flPenetrationDistance = 1000;
		break;
	}

	case BULLET_PLAYER_762MM:
	{
		iPenetrationPower = 39;
		flPenetrationDistance = 5000;
		break;
	}

	case BULLET_PLAYER_556MM:
	{
		iPenetrationPower = 35;
		flPenetrationDistance = 4000;
		break;
	}

	case BULLET_PLAYER_338MAG:
	{
		iPenetrationPower = 45;
		flPenetrationDistance = 8000;
		break;
	}

	case BULLET_PLAYER_57MM:
	{
		iPenetrationPower = 30;
		flPenetrationDistance = 2000;
		break;
	}

	case BULLET_PLAYER_357SIG:
	{
		iPenetrationPower = 25;
		flPenetrationDistance = 800;
		break;
	}

	default:
	{
		iPenetrationPower = 0;
		flPenetrationDistance = 0;
		break;
	}
	}
}

// 曳光轨迹：用 3d 模型沿弹道飞行，模型缺失时退回引擎原生 TE_TRACER 光条
int EV_HLDM_CheckTracer(int idx, float *vecSrc, float *end, float *forward, float *right, int iBulletType, int iTracerFreq, int *tracerCount)
{
	int tracer = 0;
	int i;
	qboolean player = idx >= 1 && idx <= gEngfuncs.GetMaxClients() ? true : false;

	if (iTracerFreq != 0 && ((*tracerCount)++ % iTracerFreq) == 0)
	{
		vec3_t vecTracerSrc;

		if (player)
		{
			vec3_t offset(0, 0, -4);

			// adjust tracer position for player
			for (i = 0; i < 3; i++)
			{
				vecTracerSrc[i] = vecSrc[i] + offset[i] + right[i] * 2 + forward[i] * 16;
			}
		}
		else
		{
			VectorCopy(vecSrc, vecTracerSrc);
		}

		if (iTracerFreq != 1)		// guns that always trace also always decal
			tracer = 1;

		gEngfuncs.pEfxAPI->R_TracerEffect( vecTracerSrc, end );
	}

	return tracer;
}


void EV_HLDM_FireBullets(int idx, float *forward, float *right, float *up, int cShots, float *vecSrc, float *vecDirShooting, float *vecSpread, float flDistance, int iBulletType, int iTracerFreq, int *tracerCount, int iPenetration, int iAttachment, bool lefthand, float srcofs)
{
	int i;
	pmtrace_t tr;
	int tracer;
	int iPenetrationPower;
	float flPenetrationDistance;
	float flCurrentDistance;
	vec3_t vecStart;
	char chTextureType = CHAR_TEX_CONCRETE;
	float flScale = 0.4;
	float flTempDistance;
	int iSourcePenetration = iPenetration;
	int r = 40, g = 40, b = 40;
	BOOL bCreatedEffects = FALSE;

	EV_DescribeBulletTypeParameters(iBulletType, iPenetrationPower, flPenetrationDistance);

	if (lefthand == 0)
	{
		vecSrc[0] -= right[0] * srcofs;
		vecSrc[1] -= right[1] * srcofs;
		vecSrc[2] -= right[2] * srcofs;
	}
	else
	{
		vecSrc[0] += right[0] * srcofs;
		vecSrc[1] += right[1] * srcofs;
		vecSrc[2] += right[2] * srcofs;
	}

	int iPower = iPenetrationPower * 2;
	bool bStreakSplash = false;
	bool bWaterImpact = false;

	int iBeamModelIndex = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/laserbeam.spr");

	if (cShots >= 1)
	{
		VectorCopy(vecSrc, vecStart);
		int iShots = cShots;
		float x, y, z;
		vec3_t vecDir, vecEnd;

		while (iShots > 0)
		{
			if (iBulletType == BULLET_PLAYER_BUCKSHOT)
			{
				do
				{
					x = gEngfuncs.pfnRandomFloat(-0.5, 0.5) + gEngfuncs.pfnRandomFloat(-0.5, 0.5);
					y = gEngfuncs.pfnRandomFloat(-0.5, 0.5) + gEngfuncs.pfnRandomFloat(-0.5, 0.5);
					z = x*x + y*y;
				} while (z > 1);
				for (i = 0; i < 3; i++)
				{
					vecDir[i] = vecDirShooting[i] + x * vecSpread[0] * right[i] + y * vecSpread[1] * up[i];
					vecEnd[i] = vecSrc[i] + flDistance * vecDir[i];
				}
			}
			else
			{
				for (i = 0; i < 3; i++)
				{
					vecDir[i] = vecDirShooting[i] + vecSpread[0] * right[i] + vecSpread[1] * up[i];
					vecEnd[i] = vecSrc[i] + flDistance * vecDir[i];
				}
			}

			iPenetration = iSourcePenetration;
			bCreatedEffects = FALSE;

			gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(false, true);
			gEngfuncs.pEventAPI->EV_PushPMStates();
			gEngfuncs.pEventAPI->EV_SetSolidPlayers(idx - 1);
			gEngfuncs.pEventAPI->EV_SetTraceHull(2);
			bStreakSplash = false;
			bWaterImpact = false;

			while (iPenetration > 0)
			{
				gEngfuncs.pEventAPI->EV_PlayerTrace(vecStart, vecEnd, PM_NORMAL, -1, &tr);
				// 子弹入水：只在水材质（S）播水波纹，落点在水下才检测
				if (s_bImpactWater && !bWaterImpact
					&& gEngfuncs.PM_PointContents(tr.endpos, NULL) == CONTENTS_WATER)
				{
					Vector vecWaterEntry;

					if (EV_CS16_FindWaterEntry(vecStart, tr.endpos, vecWaterEntry))
					{
						Vector vecWaterNormal(0.0f, 0.0f, 1.0f);
						EV_CS16_ImpactSprite(vecWaterEntry, vecWaterNormal, CHAR_TEX_SLOSH, 1.0f);
						bWaterImpact = true;
					}
				}

				tracer = EV_HLDM_CheckTracer(idx, vecStart, vecEnd, forward, right, iBulletType, iTracerFreq, tracerCount);
				flCurrentDistance = tr.fraction * flDistance;
				if (flCurrentDistance <= 0.0)
					break;

				if (!bCreatedEffects)
				{
					bCreatedEffects = TRUE;
					vec3_t source;
					if (EV_IsLocal(idx))
						source = gEngfuncs.GetViewModel()->attachment[iAttachment];
					else
						source = gEngfuncs.GetEntityByIndex(idx)->attachment[0];

					if (cl_tracereffect->value)
						gEngfuncs.pEfxAPI->R_TracerParticles(source, (tr.endpos - source).Normalize() * 6000, (tr.endpos - source).Length() / 6000);
					if (cl_gunbubbles->value)
					{
						Vector end, dir;
						dir = vecDir;

						for (int i = 0; i < 3; i++)
						{
							end[i] = tr.endpos[i] - 5.0 * vecDir[i];
						}

						if (gEngfuncs.PM_PointContents(end, NULL) == CONTENTS_WATER)
						{
							int sModelIndexBubbles = gEngfuncs.pEventAPI->EV_FindModelIndex("sprites/bubble.spr");

							if (cl_gunbubbles->value == 2)
							{
								cl_entity_t *ent;
								vec3_t src(vecSrc);

								if (EV_IsLocal(idx))
								{
									ent = gEngfuncs.GetViewModel();
									src = ent->attachment[iAttachment];
									dir = (end - src).Normalize();
								}

								vec3_t dir = (end - src).Normalize();

								float height, distance;

								if (gEngfuncs.PM_PointContents(src, NULL) == CONTENTS_WATER)
								{
									height = src.z - end.z;
									distance = (end - src).Length();

									if (height < 20)
										height = 20;
								}
								else
								{
									Vector test = end;

									while (gEngfuncs.PM_PointContents(test, NULL) == CONTENTS_WATER)
									{
										test.z += 2;
									}

									height = test.z - end.z - 5 - 2;
									distance = (end - src).Length();

									src = end - dir * (height / (src.z - end.z) * distance);
								}

								int count = (src - end).Length() / 8;

								if (count && height)
									gEngfuncs.pEfxAPI->R_BubbleTrail(src, end, height, sModelIndexBubbles, count, 2.0);
							}
							else
							{
								Vector mins, maxs;
								mins.x = tr.endpos[0] - 2.0;
								mins.y = tr.endpos[1] - 2.0;
								mins.z = tr.endpos[2] - 2.0;
								maxs.x = tr.endpos[0] + 15.0;
								maxs.y = tr.endpos[1] + 15.0;
								maxs.z = tr.endpos[2] + 15.0;

								gEngfuncs.pEfxAPI->R_Bubbles(mins, maxs, 20, sModelIndexBubbles, 10, 2.0);
							}
						}
					}
				}

				// metal stops the bullet on the client side too, otherwise the
				// predicted decal would keep going through the wall
				if ( tr.fraction != 1.0f && EV_CS16_TraceTextureType( &tr, vecStart, vecEnd ) == CHAR_TEX_METAL )
					iPenetration = 0;

				if ( iPenetration > 0 )
					iPenetration--;
				if (flCurrentDistance > flPenetrationDistance)
					iPenetration = 0;
				flTempDistance = flCurrentDistance;
				// 每一颗弹丸都独立取材质（静默），弹痕 / 火花 / 穿透判断都跟着真实表面走；
				// 命中音单独只响一次：曳光弹道帧不响，霰弹只由第一颗弹丸响
				chTextureType = EV_CS16_TraceTextureType( &tr, vecStart, vecEnd );

				if ( !tracer && !( iBulletType == BULLET_PLAYER_BUCKSHOT && iShots != (int)cShots ) )
					EV_HLDM_PlayTextureSound( idx, &tr, vecStart, vecEnd, iBulletType );

				switch (chTextureType)
				{
					case CHAR_TEX_METAL:
						bStreakSplash = true;
						flCurrentDistance = iPower * 0.15;
						iPower = flCurrentDistance;
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
					case CHAR_TEX_CONCRETE:
						bStreakSplash = true;
						r = g = b = 65;
						flCurrentDistance = iPower * 0.25;
						iPower = flCurrentDistance;
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
					case CHAR_TEX_GRATE:
					case CHAR_TEX_VENT:
						bStreakSplash = true;
						flCurrentDistance = iPower * 0.5;
						iPower = flCurrentDistance;
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
					case CHAR_TEX_TILE:
						bStreakSplash = true;
						flCurrentDistance = iPower * 0.65;
						iPower = flCurrentDistance;
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
					case CHAR_TEX_COMPUTER:
						bStreakSplash = true;
						flCurrentDistance = iPower * 0.4;
						iPower = flCurrentDistance;
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
					case CHAR_TEX_WOOD:
						bStreakSplash = false;
						r = 75;
						g = 42;
						b = 15;
						flScale = 0.5;
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
					default:
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
						break;
				}

				if (!iPenetration)
					break;
				flDistance = (flDistance - flTempDistance) * 0.5;
				vecStart = iPower * vecDir + tr.endpos - vecDir;
				vecEnd = vecDir * flDistance + vecStart;

				float flDepth = 1.0;

				if (iPower > 1)
				{
					while (1)
					{
						gEngfuncs.pEventAPI->EV_SetTraceHull(2);
						gEngfuncs.pEventAPI->EV_PlayerTrace(tr.endpos + vecDir * flDepth, tr.endpos + vecDir * flDepth * 2, PM_NORMAL, -1, &tr);
						if (tr.startsolid)
						{
							if (tr.inopen)
								break;
						}
						flDepth += 1.0;
						if (flDepth >= iPower)
							break;
					}
					if (flDepth < iPower)
						EV_HLDM_DecalGunshot(&tr, iBulletType, flScale, r, g, b, bStreakSplash, chTextureType);
				}
				continue;
			}
			gEngfuncs.pEventAPI->EV_PopPMStates();
			iShots--;
		}
	}
}

void EV_HLDM_FireBullets(int idx, float *forward, float *right, float *up, int cShots, float *vecSrc, float *vecDirShooting, float *vecSpread, float flDistance, int iBulletType, int iPenetration)
{
        // 参考安卓版（CrossStrike）曳光事件：基础武器开火绘制子弹飞行轨迹线（枪口→命中点）
    static int tracerCount = 0;                     // 跨调用计数，每 iTracerFreq 发画一条曳光
    return EV_HLDM_FireBullets(idx, forward, right, up, cShots, vecSrc, vecDirShooting, vecSpread, flDistance, iBulletType, 2, &tracerCount, iPenetration, 0, false, 0.0f);
}

void EV_CS16Client_KillEveryRound( TEMPENTITY *te, float frametime, float current_time )
{
	if( g_flRoundTime > te->entity.curstate.fuser4 )
	{
		// Mark it die on next TempEntUpdate
		te->die = 0.0f;
		// Set null renderamt, so it will be invisible now
		// Also it will die immediately, if FTEMP_FADEOUT was set
		te->entity.curstate.renderamt = 0;
	}
}

void RemoveBody(TEMPENTITY *te, float frametime, float current_time)
{
	// go underground...
	/*if ( current_time >= 2 * te->entity.curstate.fuser2 + 5.0 )
		te->entity.origin.z -= 5.0 * frametime;*/
}

void HitBody(TEMPENTITY *ent, pmtrace_s *ptr)
{
	/*if ( ptr->plane.normal.z > 0.0 )
		ent->flags |= FTENT_NONE;*/
}


void CreateCorpse(Vector *p_vOrigin, Vector *p_vAngles, const char *pModel, float flAnimTime, int iSequence, int iBody)
{
	int modelIdx = gEngfuncs.pEventAPI->EV_FindModelIndex(pModel);
	vec3_t null(0, 0, 0);
	TEMPENTITY *model = gEngfuncs.pEfxAPI->R_TempModel( (float*)p_vOrigin,
														null,
														(float*)p_vAngles,
														gEngfuncs.pfnGetCvarFloat("cl_corpsestay"),
														modelIdx,
														0 );

	if(model)
	{
		//model->frameMax = -1;
		model->entity.curstate.animtime = flAnimTime;
		model->entity.curstate.framerate = 1.0;
		model->entity.curstate.frame = 0;
		model->entity.curstate.sequence = iSequence;
		model->entity.curstate.body = iBody;
		model->entity.curstate.fuser1 = gHUD.m_flTime + 1.0;
		model->entity.curstate.fuser2 = gEngfuncs.pfnGetCvarFloat("cl_corpsestay") + gHUD.m_flTime;
		model->hitcallback = HitBody;
		model->callback = RemoveBody;
	}
}

// ----------------------------------------------------------------------------
// 玩家涉水波纹：在水里移动时按步距在脚边水面补一个水花
// 由 HUD_Frame 每帧调用
// ----------------------------------------------------------------------------


// ----------------------------------------------------------------------------
// 玩家涉水波纹：在水里移动时按步距在脚边水面补一个水花
// 两个入口：
//   本地玩家 —— HUD_PlayerMove（pmove 的 waterlevel 最准，浅水也判得出）
//   其他玩家 —— HUD_Frame 遍历实体 + 点查询 + 位置差分
// ----------------------------------------------------------------------------
#define IMPACT_RIPPLE_SLOTS 34

// 远程玩家的采样高度（相对脚底）。浅水只有 1~3 单位厚，
// 用 4 单位步进会整个漏掉，所以脚踝这一段必须密
static const float s_flRippleProbeZ[] =
{
	-30.0f, -26.0f, -22.0f, -18.0f, -14.0f, -10.0f, -6.0f, -3.0f, -1.0f, 0.0f,
	1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 11.0f, 15.0f, 20.0f, 26.0f
};

#define IMPACT_RIPPLE_PROBES (int)( sizeof( s_flRippleProbeZ ) / sizeof( s_flRippleProbeZ[0] ))

static Vector s_vecRipplePrev[IMPACT_RIPPLE_SLOTS];
static float s_flRippleAccum[IMPACT_RIPPLE_SLOTS];
static bool s_bRippleValid[IMPACT_RIPPLE_SLOTS];
static float s_flRippleLastTime[IMPACT_RIPPLE_SLOTS];	// 上次放波纹的时间，防连发

// 内容值归一化：有些路径会把 translucent 等位域标志或进来，
// 那样 -3 会变成 65533，直接和 CONTENTS_WATER 比较就永远不相等
static int EV_CS16_NormContents(int cont)
{
	if (cont > 0 && (cont & 0x10000))
		return (int)(cont | 0xFFFF0000);	// 65533 -> -3

	return cont;
}

// 液体判定：水、泥浆、岩浆都算液体
static bool EV_CS16_IsLiquidAt(const float *p)
{
	int cont = EV_CS16_NormContents(gEngfuncs.PM_PointContents((float *)p, NULL));

	// CONTENTS_WATER = -3 / SLIME = -4 / LAVA = -5
	return (cont <= CONTENTS_WATER && cont >= CONTENTS_LAVA) ? true : false;
}

// 从“已经确认在水里”的参考高度往上定位水面。
// 不再要求参考点本身是液体：脚底点常落在水底实体里，
// 那样旧写法会直接失败，波纹就被埋到脚下看不见
static bool EV_CS16_WaterSurfaceFrom(const float *pXY, float flRefZ, float &flOutZ)
{
	float p[3] = { pXY[0], pXY[1], flRefZ };
	float flLo = flRefZ;
	bool bFound = false;

	if (EV_CS16_IsLiquidAt(p))
	{
		bFound = true;
	}
	else
	{
		for (int i = 1; i <= 10; ++i)
		{
			p[2] = flRefZ + (float)i * 2.0f;

			if (EV_CS16_IsLiquidAt(p))
			{
				flLo = p[2];
				bFound = true;
				break;
			}
		}
	}

	if (!bFound)
		return false;

	for (int i = 1; i <= 60; ++i)
	{
		p[2] = flLo + (float)i * 2.0f;

		if (!EV_CS16_IsLiquidAt(p))
		{
			float flHi = p[2];

			// 二分，把水面收敛到 0.1 单位以内
			for (int j = 0; j < 5; ++j)
			{
				float flMid = (flLo + flHi) * 0.5f;
				p[2] = flMid;

				if (EV_CS16_IsLiquidAt(p))
					flLo = flMid;
				else
					flHi = flMid;
			}

			flOutZ = flLo;
			return true;
		}

		flLo = p[2];
	}

	return false;
}

// 在脚边水面放一个水花
static void EV_CS16_SpawnRipple(int iSlot, const float *pFoot, float flRefZ)
{
	float flWaterZ;

	if (!EV_CS16_WaterSurfaceFrom(pFoot, flRefZ, flWaterZ))
	{
		// 定位失败就压在参考高度上，至少保证看得见
		flWaterZ = flRefZ;
	}

	Vector vecPos(pFoot[0], pFoot[1], flWaterZ + s_flRippleZOffset);
	Vector vecNormal(0.0f, 0.0f, 1.0f);

	float flMul = (s_flImpactScale > 0.0001f) ? (s_flRippleScale / s_flImpactScale) : 1.0f;

	EV_CS16_ImpactSprite(vecPos, vecNormal, CHAR_TEX_SLOSH, flMul);

	s_flRippleLastTime[iSlot] = (float)gEngfuncs.GetClientTime();
}

// 单个位置的涉水进度推进；flRefZ 是已知在水里的高度
static void EV_CS16_RippleStep(int iSlot, const float *pFoot, bool bInWater, float flRefZ)
{
	if (iSlot < 0 || iSlot >= IMPACT_RIPPLE_SLOTS)
		return;

	if (!bInWater || !pFoot)
	{
		s_bRippleValid[iSlot] = false;
		return;
	}

	Vector vecCur(pFoot[0], pFoot[1], pFoot[2]);
	float flTime = (float)gEngfuncs.GetClientTime();

	if (!s_bRippleValid[iSlot])
	{
		s_vecRipplePrev[iSlot] = vecCur;
		s_flRippleAccum[iSlot] = 0.0f;
		s_bRippleValid[iSlot] = true;

		// 刚入水：从岸上跳进水里、跳跃落回水面，都立刻溅一下
		if (flTime - s_flRippleLastTime[iSlot] > 0.4f)
			EV_CS16_SpawnRipple(iSlot, pFoot, flRefZ);

		return;
	}

	Vector vecDelta = vecCur - s_vecRipplePrev[iSlot];

	s_vecRipplePrev[iSlot] = vecCur;

	float flMoveH = sqrtf(vecDelta[0] * vecDelta[0] + vecDelta[1] * vecDelta[1]);
	float flMoveZ = fabsf(vecDelta[2]);

	// 垂直起落：水里跳跃，脚底还泡在水里，水平没动但会溅水
	if (flMoveZ > 6.0f && flTime - s_flRippleLastTime[iSlot] > 0.25f)
	{
		EV_CS16_SpawnRipple(iSlot, pFoot, flRefZ);
		s_flRippleAccum[iSlot] = 0.0f;
		return;
	}

	if (flMoveH < 0.3f)
		return;		// 站着不动

	s_flRippleAccum[iSlot] += flMoveH;

	if (s_flRippleAccum[iSlot] < s_flRippleDistance)
		return;

	s_flRippleAccum[iSlot] = 0.0f;

	if (flTime - s_flRippleLastTime[iSlot] > 0.15f)
		EV_CS16_SpawnRipple(iSlot, pFoot, flRefZ);
}

// 地图是否已经加载好：world 实体的模型非空才算进图
static bool EV_CS16_WorldReady(void)
{
	cl_entity_t *pWorld = gEngfuncs.GetEntityByIndex(0);

	return (pWorld && pWorld->model) ? true : false;
}

// 本地玩家：由 HUD_PlayerMove 每次 pmove 调用。
// waterlevel 是 pmove 自己算的，浅水也准，不用点查询
void EV_CS16_PlayerMoveRipple(const float *pOrigin, int iWaterLevel)
{
	if (!EV_CS16_WorldReady())
		return;

	if (iWaterLevel <= 0)
	{
		s_bRippleValid[0] = false;
		return;
	}

	EV_CS16_LoadImpactCfg();

	if (!s_bImpactEnabled || !s_bImpactRipple)
		return;

	EV_CS16_RippleStep(0, pOrigin, true, pOrigin[2]);
}

// 其他玩家：HUD_Frame 每帧遍历
void EV_CS16_FrameRipple(void)
{
	// 主菜单 / 连接中 / 加载中，worldmodel 还没准备好，
	// 这时去调 PM_PointContents 会碰到空的 BSP 树，直接闪退
	if (!EV_CS16_WorldReady())
		return;

	EV_CS16_LoadImpactCfg();

	if (!s_bImpactEnabled || !s_bImpactRipple)
		return;

	cl_entity_t *pLocal = gEngfuncs.GetLocalPlayer();
	int iLocal = pLocal ? pLocal->index : -1;
	int iMaxClients = gEngfuncs.GetMaxClients();

	// 菜单阶段引擎会把 maxclients 临时压成 1，这里兜一下
	if (iMaxClients <= 1)
		iMaxClients = 32;

	if (iMaxClients > IMPACT_RIPPLE_SLOTS - 1)
		iMaxClients = IMPACT_RIPPLE_SLOTS - 1;

	for (int i = 1; i <= iMaxClients; ++i)
	{
		if (i == iLocal)
			continue;	// 自己走 PlayerMove 那条路，别重复

		cl_entity_t *ent = gEngfuncs.GetEntityByIndex(i);

		// 没模型说明这个槽位还没人，别去查它的点
		if (!ent || !ent->model)
		{
			s_bRippleValid[i] = false;
			continue;
		}

		// 自检：不管有没有水，直接在脚下放一个，用来确认遍历和渲染都通
		if (s_iRippleDebug)
		{
			float flNow = (float)gEngfuncs.GetClientTime();

			if (flNow - s_flRippleLastTime[i] > 0.3f)
				EV_CS16_SpawnRipple(i, ent->origin, ent->origin[2]);

			continue;
		}

		// 按高度表采样，脚踝那一段密一点，避免漏掉薄水层
		bool bInWater = false;
		float flProbeZ = ent->origin[2];
		float p[3];

		for (int k = 0; k < IMPACT_RIPPLE_PROBES; ++k)
		{
			p[0] = ent->origin[0];
			p[1] = ent->origin[1];
			p[2] = ent->origin[2] + s_flRippleProbeZ[k];

			if (EV_CS16_IsLiquidAt(p))
			{
				bInWater = true;
				flProbeZ = p[2];	// 记最高的命中点，作为水面定位的起点
			}
		}

		EV_CS16_RippleStep(i, ent->origin, bInWater, flProbeZ);
	}
}

// 服务端发来的涉水波纹坐标（水面高度已经在服务端算好）
void EV_CS16_WaterRippleAt(float x, float y, float z)
{
	EV_CS16_LoadImpactCfg();

	if (!s_bImpactEnabled || !s_bImpactRipple)
		return;

	// 服务端只给水面高度，高度微调统一由客户端的 RippleZOffset 决定
	Vector vecPos(x, y, z + s_flRippleZOffset);
	Vector vecNormal(0.0f, 0.0f, 1.0f);

	float flMul = (s_flImpactScale > 0.0001f) ? (s_flRippleScale / s_flImpactScale) : 1.0f;

	EV_CS16_ImpactSprite(vecPos, vecNormal, CHAR_TEX_SLOSH, flMul);
}

// 重新加载配置：每次进图/换图调用，改完 txt 不用杀进程重启
void EV_CS16_ResetImpactCfg(void)
{
	s_bImpactCfgLoaded = false;
	s_iImpactMatCount = 0;
	memset(s_ImpactMats, 0, sizeof(s_ImpactMats));
}
}
