// 房间页选定的阵营 -> 真正落到游戏内的队伍
// 房间界面开图前把 cf_join_team 写成 1(潜伏者/T) 或 2(保卫者/CT)，
// 这里在进图后自动发 jointeam，把本地玩家放进对应队伍（外观由服务端一并选好）。

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "studio.h"

static cvar_t *s_pJoinTeam = NULL;
static int s_iWant = 0;
static int s_iStage = 0;
static float s_flNext = 0.0f;

void HudAutoTeam_Think( void )
{
	if( !s_pJoinTeam )
		s_pJoinTeam = CVAR_CREATE( "cf_join_team", "0", FCVAR_ARCHIVE );

	int want = (int)( s_pJoinTeam->value + 0.5f );

	if( want != 1 && want != 2 )
	{
		// 没有待办：清状态，等下一次开图
		s_iWant = 0;
		s_iStage = 0;
		return;
	}

	float now = (float)gEngfuncs.GetClientTime();

	if( want != s_iWant )
	{
		s_iWant = want;
		s_iStage = 0;
		s_flNext = now + 0.6f;	// 等地图真正起来再发命令
	}

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	if( !lp || lp->index <= 0 )
		return;

	if( s_iStage == 0 )
	{
		// 已经在目标队伍：进入选外观阶段
		if( g_iTeamNumber == want )
		{
			s_iStage = 1;
			s_flNext = now + 0.25f;
			return;
		}

		if( now >= s_flNext )
		{
			char cmd[32];
			snprintf( cmd, sizeof( cmd ), "jointeam %d", want );
			gEngfuncs.pfnClientCmd( cmd );
			s_flNext = now + 0.5f;	// 没成功就每半秒再试一次
		}
	}
	else if( s_iStage == 1 )
	{
		if( g_iTeamNumber != want )
		{
			// 队伍又被改掉（自动平衡/重新进服），回退重来
			s_iStage = 0;
			s_flNext = now + 0.3f;
			return;
		}

		if( now >= s_flNext )
		{
			// 服务端收到 jointeam 时会走 ArmoryAutoJoin，已经顺手选好外观，
			// 这里不再发 joinclass（否则会在面板已关的情况下刷 #Command_Not_Available）
			s_iStage = 2;
			s_flNext = now + 3.0f;
		}
	}
	else if( s_iStage == 2 )
	{
		if( now >= s_flNext )
		{
			// 落地完成，把待办清掉，避免换图后还强行拉人
			s_pJoinTeam->value = 0.0f;
			s_iStage = 0;
		}
	}
}
