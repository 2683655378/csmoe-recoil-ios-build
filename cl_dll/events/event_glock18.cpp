/*
*
*    This program is free software; you can redistribute it and/or modify it
*    under the terms of the GNU General Public License as published by the
*    Free Software Foundation; either version 2 of the License, or (at
*    your option) any later version.
*
*    This program is distributed in the hope that it will be useful, but
*    WITHOUT ANY WARRANTY; without even the implied warranty of
*    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
*    General Public License for more details.
*
*    You should have received a copy of the GNU General Public License
*    along with this program; if not, write to the Free Software Foundation,
*    Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*
*    In addition, as a special exception, the author gives permission to
*    link the code of this program with the Half-Life Game Engine ("HL
*    Engine") and Modified Game Libraries ("MODs") developed by Valve,
*    L.L.C ("Valve").  You must obey the GNU General Public License in all
*    respects for all of the code used other than the HL Engine and MODs
*    from Valve.  If you modify this file, you may extend this exception
*    to your version of the file, but you are not obligated to do so.  If
*    you do not wish to do so, delete this exception statement from your
*    version.
*
*/
#include "events.h"
#include "moe_cfg.h"	// 动作序列号/枪声也走 scripts/weapon_glock18.txt

namespace cl {
bool g_bGlockBurstMode = false;

enum glock18_e
{
	// 动作序列号与 deagle 完全一致：0 待机，1/2 开火，3 空枪，4 换弹，5 掏枪
	GLOCK18_IDLE1 = 0,
	GLOCK18_SHOOT1,
	GLOCK18_SHOOT2,
	GLOCK18_SHOOT_EMPTY,
	GLOCK18_RELOAD,
	GLOCK18_DRAW
};

enum glock18_shield_e
{
	GLOCK18_SHIELD_IDLE1,
	GLOCK18_SHIELD_SHOOT,
	GLOCK18_SHIELD_SHOOT2,
	GLOCK18_SHIELD_SHOOT_EMPTY,
	GLOCK18_SHIELD_RELOAD,
	GLOCK18_SHIELD_DRAW,
	GLOCK18_SHIELD_IDLE,
	GLOCK18_SHIELD_UP,
	GLOCK18_SHIELD_DOWN
};

static const char *GLOCK18_CfgStr( const char *pszKey, const char *pszDef )
{
	return MCFG_Str( "weapon_glock18", pszKey, pszDef );
}

// 序号 0 = 三连发枪声（FireSound），序号 1 = 半自动枪声（FireSound2）
static const char *GLOCK18_FireSound( int iIndex )
{
	return iIndex == 0 ? GLOCK18_CfgStr( "FireSound", "weapons/glock18-1.wav" )
	                   : GLOCK18_CfgStr( "FireSound2", "weapons/glock18-2.wav" );
}

void EV_Fireglock18( event_args_t *args )
{
	vec3_t ShellVelocity;
	vec3_t ShellOrigin;
	vec3_t vecSrc, vecAiming;

	int    idx = args->entindex;
	Vector origin( args->origin );
	Vector angles(
		args->iparam1 / 100.0f + args->angles[0],
		args->iparam2 / 100.0f + args->angles[1],
		args->angles[2]
		);
	Vector velocity( args->velocity );
	Vector forward, right, up;

	AngleVectors( angles, forward, right, up );

	if ( EV_IsLocal( idx ) )
	{
		++g_iShotsFired;
		EV_MuzzleFlash();
		int seq;
		if( args->bparam1 )
		{
			if( g_bHoldingShield )
				seq = GLOCK18_SHIELD_SHOOT;
			else
			{
				// 有子弹：ShootAnim1~ShootAnim2 随机挑一帧（和 deagle 一样）
				const int iShootFirst = MCFG_Int( "weapon_glock18", "ShootAnim1", GLOCK18_SHOOT1 );
				const int iShootLast  = MCFG_Int( "weapon_glock18", "ShootAnim2", GLOCK18_SHOOT2 );

				seq = Com_RandomLong( iShootFirst, iShootLast );
			}
		}
		else
		{
			if( g_bHoldingShield )
				seq = GLOCK18_SHIELD_SHOOT_EMPTY;
			else
				seq = MCFG_Int( "weapon_glock18", "EmptyAnim", GLOCK18_SHOOT_EMPTY );
		}
		gEngfuncs.pEventAPI->EV_WeaponAnimation(seq, 2);
		if( !gHUD.cl_righthand->value )
		{
			EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 36.0, -14.0, -14.0, 0);
		}
		else
		{
			EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 36.0, -14.0, 14.0, 0);
		}
	}
	else
	{
		EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 20.0, -12.0, 4.0, 0);
	}


	EV_EjectBrass(ShellOrigin, ShellVelocity, angles[ YAW ], g_iPShell, TE_BOUNCE_SHELL);

	{
		const int iSound = (((g_iWeaponFlags & WPNSTATE_GLOCK18_BURST_MODE) != 0 || g_bGlockBurstMode)
						&& !g_bHoldingShield) ? 0 : 1;

		PLAY_EVENT_SOUND( (char *)MCFG_Path( GLOCK18_FireSound( iSound ) ) );
	}

	EV_GetGunPosition( args, vecSrc, origin );
	VectorCopy( forward, vecAiming );
	Vector vSpread;
	
	vSpread.x = args->fparam1;
	vSpread.y = args->fparam2;
	EV_HLDM_FireBullets( idx,
		forward, right,	up,
		1, vecSrc, vecAiming,
		vSpread, 4096.0, BULLET_PLAYER_9MM,
		2 );
}
}
