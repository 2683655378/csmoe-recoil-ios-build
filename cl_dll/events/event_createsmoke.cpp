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

#include "com_model.h"
#include "moe_cfg.h"	// 烟雾云团的数量 / 大小 / 时长 / 颜色都走 scripts/weapon_smokegrenade.txt

namespace cl {

// 配置只在第一次播放时读一次（txt 改完要完全重启进程才生效，和武器表一致）
struct smoke_cfg_s
{
	float flCount;			// 起爆瞬间生成几团大烟
	float flScale;			// 初始大小
	float flLife;			// 每团存活秒数
	float flFadeTime;		// 多少秒后开始变淡
	float flFadeRate;		// 每秒淡出多少 alpha
	float flAlpha;			// 初始不透明度
	float flColorMin;		// 灰度下限
	float flColorMax;		// 灰度上限
	float flJitter;			// 起爆水平随机半径
	float flRise;			// 起爆抬高
	float flDriftMin;		// 漂移速度下限
	float flDriftMax;		// 漂移速度上限
	float flPuffRate;		// 每秒补烟的 sprite 帧率
	float flPuffAlphaMin;
	float flPuffAlphaMax;
	float flPuffSpeedMin;	// 每秒补烟的初速
	float flPuffSpeedMax;
};

static smoke_cfg_s g_SmokeCfg;
static bool g_bSmokeCfgReady = false;

static void LoadSmokeCfg( void )
{
	if( g_bSmokeCfgReady )
		return;

	const char *pszFile = "weapon_smokegrenade";

	g_SmokeCfg.flCount			= MCFG_Float( pszFile, "SmokeCloudCount", 20.0f );
	g_SmokeCfg.flScale			= MCFG_Float( pszFile, "SmokeCloudScale", 5.0f );
	g_SmokeCfg.flLife			= MCFG_Float( pszFile, "SmokeCloudLife", 30.0f );
	g_SmokeCfg.flFadeTime		= MCFG_Float( pszFile, "SmokeCloudFadeTime", 15.0f );
	g_SmokeCfg.flFadeRate		= MCFG_Float( pszFile, "SmokeCloudFadeRate", 18.0f );
	g_SmokeCfg.flAlpha			= MCFG_Float( pszFile, "SmokeCloudAlpha", 255.0f );
	g_SmokeCfg.flColorMin		= MCFG_Float( pszFile, "SmokeCloudColorMin", 210.0f );
	g_SmokeCfg.flColorMax		= MCFG_Float( pszFile, "SmokeCloudColorMax", 230.0f );
	g_SmokeCfg.flJitter			= MCFG_Float( pszFile, "SmokeCloudJitter", 100.0f );
	g_SmokeCfg.flRise			= MCFG_Float( pszFile, "SmokeCloudRise", 30.0f );
	g_SmokeCfg.flDriftMin		= MCFG_Float( pszFile, "SmokeCloudDriftMin", -5.0f );
	g_SmokeCfg.flDriftMax		= MCFG_Float( pszFile, "SmokeCloudDriftMax", 5.0f );
	g_SmokeCfg.flPuffRate		= MCFG_Float( pszFile, "SmokePuffFramerate", 6.0f );
	g_SmokeCfg.flPuffAlphaMin	= MCFG_Float( pszFile, "SmokePuffAlphaMin", 180.0f );
	g_SmokeCfg.flPuffAlphaMax	= MCFG_Float( pszFile, "SmokePuffAlphaMax", 200.0f );
	g_SmokeCfg.flPuffSpeedMin	= MCFG_Float( pszFile, "SmokePuffSpeedMin", 10.0f );
	g_SmokeCfg.flPuffSpeedMax	= MCFG_Float( pszFile, "SmokePuffSpeedMax", 30.0f );

	if( g_SmokeCfg.flCount < 1.0f )		g_SmokeCfg.flCount = 1.0f;
	if( g_SmokeCfg.flCount > 64.0f )	g_SmokeCfg.flCount = 64.0f;
	if( g_SmokeCfg.flScale <= 0.0f )	g_SmokeCfg.flScale = 0.1f;
	if( g_SmokeCfg.flLife <= 0.0f )		g_SmokeCfg.flLife = 30.0f;
	if( g_SmokeCfg.flFadeTime < 0.0f )	g_SmokeCfg.flFadeTime = 0.0f;
	if( g_SmokeCfg.flAlpha < 0.0f )		g_SmokeCfg.flAlpha = 0.0f;
	if( g_SmokeCfg.flAlpha > 255.0f )	g_SmokeCfg.flAlpha = 255.0f;

	g_bSmokeCfgReady = true;
}

void EV_Smoke_FadeOut( struct tempent_s *te, float frametime, float currenttime )
{
	if( te->entity.curstate.renderamt > 0 && currenttime >= te->entity.curstate.fuser3 )
	{
		te->entity.curstate.renderamt = 255.0f - (currenttime - te->entity.curstate.fuser3) * te->entity.baseline.renderamt ;
		if( te->entity.curstate.renderamt < 0 ) te->entity.curstate.renderamt = 0;
	}
	EV_CS16Client_KillEveryRound( te, frametime, currenttime );
}


void EV_CreateSmoke(event_args_s *args)
{
	TEMPENTITY *pTemp;

	LoadSmokeCfg();

	if( !args->bparam2 ) //first explosion
	{
		const model_t *pGasModel = gEngfuncs.GetSpritePointer(gHUD.m_hGasPuff);

		for( int i = 0; i < (int)g_SmokeCfg.flCount; i++ )
		{
			// randomize smoke cloud position
			Vector org(args->origin);
			org.x += Com_RandomFloat( -g_SmokeCfg.flJitter, g_SmokeCfg.flJitter );
			org.y += Com_RandomFloat( -g_SmokeCfg.flJitter, g_SmokeCfg.flJitter );
			org.z += g_SmokeCfg.flRise; 

			pTemp = gEngfuncs.pEfxAPI->CL_TempEntAlloc( org, (model_s*)pGasModel );
			if( pTemp )
			{
				// don't die when animation is ended
				pTemp->flags |= (FTENT_SPRANIMATELOOP | FTENT_COLLIDEWORLD | FTENT_CLIENTCUSTOM);
				pTemp->die = gEngfuncs.GetClientTime() + g_SmokeCfg.flLife;
				pTemp->callback = EV_Smoke_FadeOut;
				pTemp->entity.curstate.fuser3 = gEngfuncs.GetClientTime() + g_SmokeCfg.flFadeTime; // start fading
				pTemp->entity.curstate.fuser4 = gEngfuncs.GetClientTime(); // entity creation time

				pTemp->entity.curstate.renderamt = g_SmokeCfg.flAlpha;
				pTemp->entity.curstate.rendermode = kRenderTransTexture;
				pTemp->entity.curstate.rendercolor.r = Com_RandomLong( (int)g_SmokeCfg.flColorMin, (int)g_SmokeCfg.flColorMax );
				pTemp->entity.curstate.rendercolor.g = Com_RandomLong( (int)g_SmokeCfg.flColorMin, (int)g_SmokeCfg.flColorMax );
				pTemp->entity.curstate.rendercolor.b = Com_RandomLong( (int)g_SmokeCfg.flColorMin, (int)g_SmokeCfg.flColorMax );
				pTemp->entity.curstate.scale = g_SmokeCfg.flScale;

				// make it move slowly
				pTemp->entity.baseline.origin.x = Com_RandomFloat( g_SmokeCfg.flDriftMin, g_SmokeCfg.flDriftMax );
				pTemp->entity.baseline.origin.y = Com_RandomFloat( g_SmokeCfg.flDriftMin, g_SmokeCfg.flDriftMax );
				pTemp->entity.baseline.renderamt = g_SmokeCfg.flFadeRate;
			}
		}
	}
	else // second and other
	{
		pTemp = gEngfuncs.pEfxAPI->R_DefaultSprite( args->origin, g_iBlackSmoke, g_SmokeCfg.flPuffRate );

		if( pTemp )
		{
			pTemp->flags |= (FTENT_CLIENTCUSTOM | FTENT_COLLIDEWORLD);
			pTemp->callback = EV_CS16Client_KillEveryRound;
			pTemp->entity.curstate.fuser4 = gEngfuncs.GetClientTime();

			pTemp->entity.curstate.rendermode = kRenderTransTexture;
			pTemp->entity.curstate.renderfx = kRenderFxNone;
			pTemp->entity.curstate.rendercolor.r = Com_RandomLong( (int)g_SmokeCfg.flColorMin, (int)g_SmokeCfg.flColorMax );
			pTemp->entity.curstate.rendercolor.g = Com_RandomLong( (int)g_SmokeCfg.flColorMin, (int)g_SmokeCfg.flColorMax );
			pTemp->entity.curstate.rendercolor.b = Com_RandomLong( (int)g_SmokeCfg.flColorMin, (int)g_SmokeCfg.flColorMax );
			pTemp->entity.curstate.renderamt = Com_RandomLong( (int)g_SmokeCfg.flPuffAlphaMin, (int)g_SmokeCfg.flPuffAlphaMax );

			pTemp->entity.baseline.origin[0] = Com_RandomFloat( g_SmokeCfg.flPuffSpeedMin, g_SmokeCfg.flPuffSpeedMax );
		}
	}
}

}
