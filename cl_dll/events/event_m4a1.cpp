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
#include "moe_cfg.h"	// 动作序列号也走 scripts/weapon_m4a1.txt，和武器侧同一份配置

namespace cl {

// 和 AK47 同一套帧号：0 待机 / 1 换弹 / 2 掏枪 / 3~5 连发三帧 / 6 检视
// 不再有消音器的装/拆两帧，也没有 UNSIL 那一整组
enum m4a1_e
{
	M4A1_IDLE1 = 0,
	M4A1_RELOAD,
	M4A1_DRAW,
	M4A1_SHOOT1,
	M4A1_SHOOT2,
	M4A1_SHOOT3,
	M4A1_INSPECT
};

// 没有消音器，且只用一条枪声：路径读 txt 的 FireSound
static const char *M4_FireSound()
{
	return MCFG_Str( "weapon_m4a1", "FireSound", "" );	// txt 不写就没有枪声，cpp 不给默认
}

void EV_FireM4A1( event_args_t *args )
{
	vec3_t ShellVelocity;
	vec3_t ShellOrigin;
	vec3_t vecSrc, vecAiming;
	int    sequence, idx = args->entindex;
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
		// 开火帧号从 txt 读，分两套：
		//   单点（bparam1 = 0）→ ShootAnim1~3，默认 3/4/5
		//   扫射（bparam1 = 1）→ SweepAnim1~3，默认 8/9/10
		int iShootFirst, iShootLast;

		if ( args->bparam1 )
		{
			// 扫射第二发起：连发帧组（txt 不写就是 0 号帧）
			iShootFirst = MCFG_Int( "weapon_m4a1", "SweepAnim1", 0 );
			iShootLast  = MCFG_Int( "weapon_m4a1", "SweepAnim3", 0 );
		}
		else
		{
			// 单点：单发帧组
			iShootFirst = MCFG_Int( "weapon_m4a1", "ShootAnim1", 0 );
			iShootLast  = MCFG_Int( "weapon_m4a1", "ShootAnim3", 0 );
		}

		if ( iShootLast < iShootFirst )	// 配反了就退化成单帧，别让 Com_RandomLong 乱来
			iShootLast = iShootFirst;

		sequence = Com_RandomLong( iShootFirst, iShootLast );
		gEngfuncs.pEventAPI->EV_WeaponAnimation(sequence, 2);
		if( !gHUD.cl_righthand->value )
		{
			EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 20.0, -8.0, -10.0, 0);
		}
		else
		{
			EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 20.0, -8.0, 10.0, 0);
		}
	}
	else
	{
		EV_GetDefaultShellInfo( args, origin, velocity, ShellVelocity, ShellOrigin, forward, right, up, 20.0, -12.0, 4.0, 0);
	}


	EV_EjectBrass(ShellOrigin, ShellVelocity, angles[ YAW ], g_iRShell, TE_BOUNCE_SHELL);

	PLAY_EVENT_SOUND( (char *)MCFG_Path( M4_FireSound() ) );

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
