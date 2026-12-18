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
#include "moe_cfg.h"	// 动作序列号/枪声走 scripts/weapon_famas.txt

namespace cl {

enum famas_e
{
	FAMAS_IDLE = 0,
	FAMAS_RELOAD,
	FAMAS_DRAW,
	FAMAS_SHOOT1,
	FAMAS_SHOOT2,
	FAMAS_SHOOT3
};

static const char *FAMAS_FireSound( int iIndex )
{
	return iIndex == 0 ? MCFG_Str( "weapon_famas", "FireSound", "weapons/famas-1.wav" )
	                   : MCFG_Str( "weapon_famas", "FireSound2", "weapons/famas-2.wav" );
}

void EV_FireFAMAS( event_args_t *args )
{
	vec3_t ShellVelocity;
	vec3_t ShellOrigin;
	vec3_t vecSrc, vecAiming;

	int idx = args->entindex;
	Vector origin( args->origin );
	Vector angles(
		args->iparam1 / 10000000.0f + args->angles[0],
		args->iparam2 / 10000000.0f + args->angles[1],
		args->angles[2]
		);
	Vector velocity( args->velocity );
	Vector forward, right, up;

	AngleVectors( angles, forward, right, up );

	if ( EV_IsLocal( idx ) )
	{
		++g_iShotsFired;
		EV_MuzzleFlash();
		// bparam1 = 0：单点 / 三连发的每一发，走 ShootAnim1~3（3/4/5 随机）
		// bparam1 = 1：全自动连发的后续发，走 SweepAnim1~3（8/9/10 随机），松手由服务端补 11
		// 三连发模式：三发一律 3/4/5；只有全自动的后续发才走 8/9/10。
		// 直接看客户端自己的武器状态位，不依赖服务端传参，切模式后不会串帧。
		const bool bBurstMode = (g_iWeaponFlags & WPNSTATE_FAMAS_BURST_MODE) != 0;

		const bool bSweep = (args->bparam1 != 0) && !bBurstMode;

		int iSeq = bSweep
			? Com_RandomLong(MCFG_Int("weapon_famas", "SweepAnim1", 8), MCFG_Int("weapon_famas", "SweepAnim3", 10))
			: Com_RandomLong(MCFG_Int("weapon_famas", "ShootAnim1", FAMAS_SHOOT1), MCFG_Int("weapon_famas", "ShootAnim3", FAMAS_SHOOT3));

		gEngfuncs.pEventAPI->EV_WeaponAnimation(iSeq, 2);
		if( !gHUD.cl_righthand->value )
		{
			EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 17.0, -8.0, -14.0, 0);
		}
		else
		{
			EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 17.0, -8.0, 14.0, 0);
		}
	}
	else
	{
		EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 20.0, -12.0, 4.0, 0);
	}

	EV_EjectBrass(ShellOrigin, ShellVelocity, angles[ YAW ], g_iRShell, TE_BOUNCE_SHELL);

	PLAY_EVENT_SOUND( (char *)MCFG_Path( FAMAS_FireSound( Com_RandomLong(0, 1) ) ) );

	EV_GetGunPosition( args, vecSrc, origin );
	VectorCopy( forward, vecAiming );
	Vector vSpread;
	
	vSpread.x = args->fparam1;
	vSpread.y = args->fparam2;
	EV_HLDM_FireBullets( idx,
		forward, right,	up,
		1, vecSrc, vecAiming,
		vSpread, 8192.0, BULLET_PLAYER_556MM,
		2 );
}

}
