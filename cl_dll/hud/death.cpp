/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// death notice
//
#include "hud.h"
#include "cjkfont.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "moe_cfg.h"

#include <string.h>
#include <stdio.h>
#include "draw_util.h"

#include "triangleapi.h"

#include <string>
#include <ctype.h>
#include <math.h>
#include <algorithm>

// 载入 gfx/vgui/killmark/<dir>/ 下的一张 TGA，兼容资源包大小写命名差异
static void KillmarkInitTexInDir( SharedTexture &tex, const char *dir, const char *name )
{
	char path[160];
	snprintf( path, sizeof( path ), "gfx/vgui/killmark/%s/%s", dir, name );
	if( R_InitTexture( tex, path ) )
		return;

	std::string lower = std::string( "gfx/vgui/killmark/" ) + dir + "/" + name;
	for( size_t i = 0; i < lower.size(); i++ )
		lower[i] = (char)tolower( lower[i] );
	R_InitTexture( tex, lower.c_str() );
}

// 判断 killmark 资源是否存在（pak 内也要能查，大小写两种都试）
static bool KillmarkFileExists( const char *path )
{
	char low[192];
	snprintf( low, sizeof( low ), "%s", path );
	for( size_t i = 0; i < strlen( low ); i++ )
		low[i] = (char)tolower( low[i] );

	int len = 0;
	byte *buf = gEngfuncs.COM_LoadFile( path, 5, &len );
	if( buf && len > 0 )
	{
		gEngfuncs.COM_FreeFile( buf );
		return true;
	}
	buf = gEngfuncs.COM_LoadFile( low, 5, &len );
	if( buf && len > 0 )
	{
		gEngfuncs.COM_FreeFile( buf );
		return true;
	}
	return false;
}

// 载入 gfx/vgui/killmark/bottom 下的一张 TGA
static void KillmarkInitTex( SharedTexture &tex, const char *name )
{
	KillmarkInitTexInDir( tex, "bottom", name );
}

// 击杀徽章反馈（gfx/vgui/killmark/1/）
enum KillBadgeType
{
	KB_FIRSTKILL = 0,
	KB_REVENGE,
	KB_C4,
	KB_C4DEFUSE,
	KB_GRENADE,
	KB_HEADSHOT,
	KB_HEADSHOT_GOLD,
	KB_KNIFE,
	KB_KNIFE_1,
	KB_KNIFE_2,
	KB_KNIFE_3,
	KB_MULTI1,
	KB_MULTI2,
	KB_MULTI3,
	KB_MULTI4,
	KB_MULTI5,
	KB_MULTI6,
	KB_WALLSHOT,
	KB_HEADWALLSHOT,			// 穿墙爆头（普通）
	KB_HEADWALLSHOT_GOLD,		// 穿墙爆头（连续爆头金）
	KB_COUNT
};


static const char *g_szKillBadgeFiles[KB_COUNT] =
{
	"FIRSTKILL", "Revenge", "badge_c4", "badge_c4defuse", "badge_grenade",
	"badge_headshot", "badge_headshot_gold",
	"badge_knife", "badge_knife_1", "badge_knife_2", "badge_knife_3",
	"badge_multi1", "badge_multi2", "badge_multi3", "badge_multi4", "badge_multi5", "badge_multi6",
	"badge_wallshot",
	"badge_headwallshot",
	"badge_headwallshot_gold"
};

float color[3];

DECLARE_MESSAGE( m_DeathNotice, DeathMsg )
DECLARE_MESSAGE( m_DeathNotice, C4Planted )
DECLARE_MESSAGE( m_DeathNotice, C4Defused )
DECLARE_MESSAGE( m_DeathNotice, CfVoice )

enum DrawBgType
{
	DB_NONE, 
	DB_KILL,
	DB_DEATH
};

struct DeathNoticeItem 
{
	char szKiller[MAX_PLAYER_NAME_LENGTH*2];
	char szVictim[MAX_PLAYER_NAME_LENGTH*2];
	int iId;	// the index number of the associated sprite
	bool bSuicide;
	bool bTeamKill;
	bool bNonPlayerKill;
	float flDisplayTime;
	float *KillerColor;
	float *VictimColor;
	int iHeadShotId;
	int iStreakLevel;	// 该条击杀通知对应的连杀等级 2..7（0 = 无，画 death/<N>kill.tga）
	bool bWallshot;		// 穿墙击杀（death/bullet_penetration.tga）
	bool bQuickScope;	// 瞬间开镜击杀（death/quick_scope.tga）
	bool bGoldHead;		// 连续爆头"金"（本条爆头且上一杀也是爆头）→ SHOT_GOLDHEAD / SHOT_WALL_GOLDHEAD
	bool bNoScope;		// 狙击枪未开镜命中 → SHOT_NOZOOMKILL
	bool bJumpKill;		// 空中命中 → SHOT_JUMPKILL
	bool bSmokeKill;	// 烟中命中 → SHOT_SMOKEKILL
	bool bFlashKill;	// 闪白后命中 → SHOT_FLASHBANGKILL
	char szWeapon[32];	// 击杀武器名，形如 "d_awp"（death/d_awp.tga）

	DrawBgType DrawBg;
};

#define MAX_DEATHNOTICES	4
#define KILLMARK_MAX		256		// 击杀图标 / KILL10 徽章队列上限
static int DEATHNOTICE_DISPLAY_TIME = 6;
static int KILLEFFECT_DISPLAY_TIME = 4;
static int KILLICON_DISPLAY_TIME = 1;

#define DEATHNOTICE_TOP		32

DeathNoticeItem rgDeathNoticeList[ MAX_DEATHNOTICES + 1 ];

// 载入 killmark/<set>/ 一整套击杀图标 + 同编号的 Sprite 帧图
void CHudDeathNotice :: LoadKillBadgeSet( int set )
{
	if( set < 1 )
		set = 1;

	char dir[24];
	snprintf( dir, sizeof( dir ), "%d", set );

	// 该编号文件夹里没有图标就退回 1 号，保证老资源照常可用
	char probe[192];
	snprintf( probe, sizeof( probe ), "gfx/vgui/killmark/%d/FIRSTKILL.tga", set );
	if( !KillmarkFileExists( probe ) )
	{
		set = 1;
		snprintf( dir, sizeof( dir ), "1" );
	}

	m_iBadgeSet = set;

	for( int i = 0; i < KB_COUNT; i++ )
	{
		m_badgeTex[i].reset();		// R_InitTexture 对已有贴图不会重载，换套必须先释放
		KillmarkInitTexInDir( m_badgeTex[i], dir, g_szKillBadgeFiles[i] );
	}

	for( int i = 0; i < 10; i++ )
	{
		m_spriteTex[i].reset();
		m_spriteTex[i] = nullptr;
	}

	m_iSpriteCount = 0;

	// 连杀五角星（flash）是 1 号套的专属资源：
	//   1 号套 → 用 killmark/flash/1~6.tga（原位置）
	//   其它套 → 只认自己的 killmark/<N>/flash/1~6.tga，没有就整颗星不显示
	for( int i = 0; i < 6; i++ )
	{
		m_flashTex[i].reset();
		m_flashTex[i] = nullptr;
	}

	char fdir[24];
	fdir[0] = '\0';
	snprintf( probe, sizeof( probe ), "gfx/vgui/killmark/%d/flash/1.tga", set );
	if( KillmarkFileExists( probe ) )
		snprintf( fdir, sizeof( fdir ), "%d/flash", set );
	else if( set == 1 )
		snprintf( fdir, sizeof( fdir ), "flash" );

	if( fdir[0] != '\0' )
	{
		for( int i = 0; i < 6; i++ )
		{
			char name[8];
			snprintf( name, sizeof( name ), "%d", i + 1 );
			KillmarkInitTexInDir( m_flashTex[i], fdir, name );
		}
	}

	// 帧图只用这一套自己文件夹里的 Sprite：别的编号文件夹里的特效不许串用，
	// 该编号文件夹没有 Sprite 就不播特效（图标照常显示）
	snprintf( probe, sizeof( probe ), "gfx/vgui/killmark/%d/Sprite/SPRITE_01.tga", set );
	if( KillmarkFileExists( probe ) )
	{
		char sdir[24];
		snprintf( sdir, sizeof( sdir ), "%d/Sprite", set );

		for( int i = 0; i < 10; i++ )
		{
			char name[16];
			snprintf( name, sizeof( name ), "SPRITE_%02d", i + 1 );
			KillmarkInitTexInDir( m_spriteTex[i], sdir, name );

			if( m_spriteTex[i] && m_spriteTex[i]->valid() )
				m_iSpriteCount = i + 1;
		}
	}
}

int CHudDeathNotice :: Init( void )
{
	gHUD.AddHudElem( this );

	HOOK_MESSAGE( DeathMsg );
	HOOK_MESSAGE( C4Planted );
	HOOK_MESSAGE( C4Defused );
	HOOK_MESSAGE( CfVoice );

	hud_deathnotice_time = CVAR_CREATE( "hud_deathnotice_time", "6", 0 );

	// CrossStrike 风格击杀图标队列（底部 10 格，gfx/vgui/killmark/bottom/*.tga）
	cl_killmark_style = CVAR_CREATE( "cl_killmark_style", "1", FCVAR_ARCHIVE );
	cl_killmark_x = CVAR_CREATE( "cl_killmark_x", "0.97", FCVAR_ARCHIVE );		// 队列右边缘（屏幕宽比例）
	cl_killmark_y = CVAR_CREATE( "cl_killmark_y", "0.75", FCVAR_ARCHIVE );		// 队列底边（屏幕高比例）
	cl_killmark_scale = CVAR_CREATE( "cl_killmark_scale", "1.0", FCVAR_ARCHIVE );	// 单图标缩放
	cl_killmark_max10 = CVAR_CREATE( "cl_killmark_max10", "256", FCVAR_ARCHIVE );	// 最多显示几枚 KILL10 徽章（上限 256）

	// CrossStrike 击杀徽章反馈（killmark/1 全套 20 枚）：底部中央单枚（CF 风格），横幅在顶部
	cl_killbadge_style = CVAR_CREATE( "cl_killbadge_style", "1", FCVAR_ARCHIVE );
	cl_killbadge_x = CVAR_CREATE( "cl_killbadge_x", "0.5", FCVAR_ARCHIVE );		// 徽章中心（屏幕宽比例）
	cl_killbadge_y = CVAR_CREATE( "cl_killbadge_y", "0.87", FCVAR_ARCHIVE );	// 底部 killmark 中心（屏幕高比例）
	cl_killbadge_scale = CVAR_CREATE( "cl_killbadge_scale", "1.0", FCVAR_ARCHIVE );	// 徽章缩放
	cl_killbadge_top_y = CVAR_CREATE( "cl_killbadge_top_y", "0.0", FCVAR_ARCHIVE );	// 横幅在 killmark 上方的额外抬高（屏高比例）
	cl_killbadge_set = CVAR_CREATE( "cl_killbadge_set", "1", FCVAR_ARCHIVE );	// 用 killmark/<N> 哪一套击杀图标
	cl_killflash = CVAR_CREATE( "cl_killflash", "1", FCVAR_ARCHIVE );			// 连杀五角星特效开关
	cl_killflash_scale = CVAR_CREATE( "cl_killflash_scale", "1.0", FCVAR_ARCHIVE );	// 五角星整体缩放
	cl_killstreak_time = CVAR_CREATE( "cl_killstreak_time", "4", FCVAR_ARCHIVE );	// 连杀判定窗口（秒）
	cl_kill_sound = CVAR_CREATE( "cl_kill_sound", "1", FCVAR_ARCHIVE );		// 击杀音效开关
	cl_kill_voice = CVAR_CREATE( "cl_kill_voice", "0", FCVAR_ARCHIVE );		// 0 = male / 1 = female

	// CF 右上角连杀提示（death/2kill … 7kill.tga）
	cl_killstreak_style = CVAR_CREATE( "cl_killstreak_style", "1", FCVAR_ARCHIVE );
	cl_killstreak_scale = CVAR_CREATE( "cl_killstreak_scale", "1.0", FCVAR_ARCHIVE );	// 行内连杀徽章缩放
	// 击杀行整体缩放（1.0 = 逆向的 1080 基准：图标 50、行距 95）
	// 默认 1.5；不存档，避免旧 config.cfg 里的旧值把新默认值盖掉
	cl_deathfeed_size = CVAR_CREATE( "cl_deathfeed_size", "2.0", 0 );
	m_flStreakTexRetry = 0.0f;
	m_iKillIconNum = 0;
	m_iKillCount = 0;
	m_iKill10Num = 0;
	m_bFirstBloodTaken = false;
	m_iFirstBloodKiller = 0;
	m_bFirstBloodShown = false;
	m_bLastHeadshot = false;
	m_bGoldHeadShot = false;
	m_iFlags = 0;
	m_iBottomBadge = -1;
	m_fBottomBadgeStart = 0.0f;
	m_fBottomBadgeDur = 0.0f;
	m_iLastKiller = 0;
	m_fLastKillTime = 0.0f;
	m_iStreak = 0;
	m_bKillFlashNormal = false;
	m_iKillerIdx = 0;
	m_flKillerShowTime = 0.0f;
	m_bKillerShow = false;
	m_iSpriteCount = 0;
for( int i = 0; i < 2; i++ )
	{
		m_iTopBadge[i] = -1;
		m_fTopBadgeStart[i] = 0.0f;
		m_fTopBadgeDur[i] = 0.0f;
	}

	return 1;
}

void CHudDeathNotice::Reset(void)
{
	m_killNums = 0;
	m_multiKills = 0;
	m_showIcon = false;
	m_showKill = false;
	m_iconIndex = 0;
	m_killEffectTime = 0;
	m_killIconTime = 0;
	// 死亡不清击杀队列（照常显示），只在换图 InitHUDData 时清空
	m_bLastHeadshot = false;
	m_bGoldHeadShot = false;
}

void CHudDeathNotice :: InitHUDData( void )
{
	memset( rgDeathNoticeList, 0, sizeof(rgDeathNoticeList) );
	// 换图才清空击杀队列与计数
	m_iKillIconNum = 0;
	m_iKillCount = 0;
	m_iKill10Num = 0;
	m_bFirstBloodTaken = false;
	m_iFirstBloodKiller = 0;
	m_bFirstBloodShown = false;
	m_iStreak = 0;
	m_iBottomBadge = -1;
	m_fBottomBadgeStart = 0.0f;
	m_fBottomBadgeDur = 0.0f;
	m_bKillerShow = false;
	m_flKillerShowTime = 0.0f;
	m_iLastKiller = 0;
	for( int i = 0; i < 2; i++ )
	{
		m_iTopBadge[i] = -1;
		m_fTopBadgeStart[i] = 0.0f;
		m_fTopBadgeDur[i] = 0.0f;
	}
	// 换图时把单次击杀图标/横幅的时间戳与开关一起清掉，
	// 否则新图 m_flTime 从小值重来，旧的 0 时间戳会被当成「刚击杀」而凭空弹图
	m_showIcon = false;
	m_showKill = false;
	m_iconIndex = 0;
	m_killIconTime = 0;
	m_killEffectTime = 0;
	m_fLastKillTime = 0.0f;
	m_bLastHeadshot = false;
	m_bGoldHeadShot = false;
	memset( m_iKillIcon, 0, sizeof( m_iKillIcon ) );
	m_bKillFlashNormal = false;
	m_iKillerIdx = 0;
	m_flKillerShowTime = 0.0f;
	m_bKillerShow = false;
}


int CHudDeathNotice :: VidInit( void )
{
	m_HUD_d_skull = gHUD.GetSpriteIndex( "d_skull" );
	m_HUD_d_headshot = gHUD.GetSpriteIndex("d_headshot");

	m_KM_Number0 = gHUD.GetSpriteIndex("KM_Number0");
	m_KM_Number1 = gHUD.GetSpriteIndex("KM_Number1");
	m_KM_Number2 = gHUD.GetSpriteIndex("KM_Number2");
	m_KM_Number3 = gHUD.GetSpriteIndex("KM_Number3");
	m_KM_KillText = gHUD.GetSpriteIndex("KM_KillText");
	m_KM_Icon_Head = gHUD.GetSpriteIndex("KM_Icon_Head");
	m_KM_Icon_Knife = gHUD.GetSpriteIndex("KM_Icon_knife");
	m_KM_Icon_Frag = gHUD.GetSpriteIndex("KM_Icon_Frag");

	// CF 右上角连杀提示贴图（death/2kill … 7kill.tga）
	LoadKillStreakTex();
	if (gHUD.m_csgohud->value)
	{
		R_InitTexture(m_killBg[0], "resource/hud/csgo/DeathNotice/KillBg_left");
		R_InitTexture(m_killBg[1], "resource/hud/csgo/DeathNotice/KillBg_center");
		R_InitTexture(m_killBg[2], "resource/hud/csgo/DeathNotice/KillBg_right");
	}
	else
	{
		R_InitTexture(m_killBg[0], "resource/Hud/DeathNotice/KillBg_left");
		R_InitTexture(m_killBg[1], "resource/Hud/DeathNotice/KillBg_center");
		R_InitTexture(m_killBg[2], "resource/Hud/DeathNotice/KillBg_right");
	}
	R_InitTexture(m_deathBg[0], "resource/Hud/DeathNotice/DeathBg_left");
	R_InitTexture(m_deathBg[1], "resource/Hud/DeathNotice/DeathBg_center");
	R_InitTexture(m_deathBg[2], "resource/Hud/DeathNotice/DeathBg_right");
	R_InitTexture(m_defaultBg[0], "resource/hud/csgo/DeathNotice/DefaultBg_left");
	R_InitTexture(m_defaultBg[1], "resource/hud/csgo/DeathNotice/DefaultBg_center");
	R_InitTexture(m_defaultBg[2], "resource/hud/csgo/DeathNotice/DefaultBg_right");

	// CrossStrike 风格击杀图标（25×40 TGA，10 格队列）
	KillmarkInitTex( m_killmarkTex[0], "null" );
	KillmarkInitTex( m_killmarkTex[1], "KILL" );
	KillmarkInitTex( m_killmarkTex[2], "HEADSHOT" );
	KillmarkInitTex( m_killmarkTex[3], "HEADSHOT_GOLD" );
	KillmarkInitTex( m_killmarkTex[4], "KILL10" );
	KillmarkInitTex( m_killmarkTex[5], "KNIFE" );

	// 被击杀提示：击杀者头顶标记（gfx/vgui/killer.tga，兼容放在 killmark/1/ 下）
	if( !R_InitTexture( m_killerTex, "gfx/vgui/killer" ) )
	{
		if( !R_InitTexture( m_killerTex, "gfx/vgui/killer.tga" ) )
			KillmarkInitTexInDir( m_killerTex, "1", "killer" );
	}

	if( !m_killerTex )
		gEngfuncs.Con_Printf( "killer.tga not found: put it in csmoe/gfx/vgui/killer.tga\n" );

	// CrossStrike 击杀徽章：按 cl_killbadge_set 指定的 killmark/<N> 载入（含 Sprite 帧图）
	m_iBadgeSet = -1;
	LoadKillBadgeSet( cl_killbadge_set ? (int)cl_killbadge_set->value : 1 );

	// 连杀五角星已随套号在 LoadKillBadgeSet 里加载（flash 专属 1 号套）
	return 1;
}

void CHudDeathNotice::Shutdown(void)
{
	std::fill(std::begin(m_killBg), std::end(m_killBg), nullptr);
	std::fill(std::begin(m_deathBg), std::end(m_deathBg), nullptr);
}

void CHudDeathNotice :: AddKillmark( int type )
{
	if( type < 0 || type > 5 )
		return;

	m_iKillIcon[m_iKillIconNum++] = type;
	if( m_iKillIconNum > KILLMARK_MAX )
		m_iKillIconNum = KILLMARK_MAX;
	m_iKillCount++;

	// 每累计满 10 杀：第 10 杀当场升级成 KILL10 面板（普通队列清空，KILL10 计数 +1）
	// 即第 10 杀 1 枚、第 20 杀 2 枚……不能等到第 11 杀才出
	if( m_iKillCount >= 10 )
	{
		m_iKillCount = 0;
		m_iKillIconNum = 0;
		memset( m_iKillIcon, 0, sizeof( m_iKillIcon ) );
		if( m_iKill10Num < KILLMARK_MAX )
			m_iKill10Num++;
	}

	m_iFlags |= HUD_DRAW;
}

void CHudDeathNotice :: DrawKillmarkQueue( void )
{
	if( !cl_killmark_style || cl_killmark_style->value == 0 )
		return;
	if( g_iUser1 )	// 观战模式下不画
		return;
	if( m_iKillIconNum <= 0 && m_iKill10Num <= 0 )
		return;

	float sc = ( cl_killmark_scale && cl_killmark_scale->value > 0.1f ) ? cl_killmark_scale->value : 1.0f;
	float w = 30.0f * sc;
	float h = 50.0f * sc;
	float gap = 2.0f * sc;
	float xRight = ScreenWidth * ( ( cl_killmark_x && cl_killmark_x->value > 0.0f ) ? cl_killmark_x->value : 0.97f );
	float yBottom = ScreenHeight * ( ( cl_killmark_y && cl_killmark_y->value > 0.0f ) ? cl_killmark_y->value : 0.75f );
	int max10 = ( cl_killmark_max10 && cl_killmark_max10->value > 0.0f ) ? (int)cl_killmark_max10->value : KILLMARK_MAX;
	if( max10 > KILLMARK_MAX )
		max10 = KILLMARK_MAX;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );

	float x = xRight;

	// KILL10 徽章固定占最右侧，多枚时向左依次排开
	int n10 = m_iKill10Num;
	if( n10 > max10 )
		n10 = max10;
	for( int i = 0; i < n10; i++ )
	{
		if( !m_killmarkTex[4] || !m_killmarkTex[4]->valid() )
			break;
		if( x - w <= 0.0f )		// 已经排到屏幕左边缘，不再继续画
			break;
		m_killmarkTex[4]->Bind();
		DrawUtils::Draw2DQuadScaled( x - w, yBottom - h, x, yBottom );
		x -= ( w + gap );
	}

	// 普通击杀图标接在 KILL10 左边继续排
	for( int i = 0; i < m_iKillIconNum; i++ )
	{
		int t = m_iKillIcon[i];
		if( t < 0 || t > 5 || t == 4 || !m_killmarkTex[t] || !m_killmarkTex[t]->valid() )
			continue;

		if( x - w <= 0.0f )		// 同上，超出屏幕左边就停
			break;
		m_killmarkTex[t]->Bind();
		DrawUtils::Draw2DQuadScaled( x - w, yBottom - h, x, yBottom );
		x -= ( w + gap );
	}

	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}

// 播放 cf 语音包里的击杀语音：cf/<male|female>/<file>
// CF 中文语音统一放在 sound/cf/male/MSG/ 下；文件按阵营分 GR（保卫）/ BL（潜伏）
static const char *CfVoiceSuffix( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	int team = 0;

	if( lp && lp->index > 0 && lp->index < MAX_PLAYERS )
		team = g_PlayerExtraInfo[lp->index].teamnumber;

	return ( team == 2 ) ? "GR" : "BL";		// 2 = CT 保卫者
}

// 本地玩家是不是女角色（角色仓库里选的是 ULP）
// 和服务端投掷物喊话用同一套判定：先看实际模型（models/player/GR_ULP、BL_ULP），
// cl_character 只作为模型还没加载时的兜底，避免客户端/服务端一边男声一边女声
static bool CfLocalIsFemale( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	// 用 player info 里的 model（"GR_ULP/BL_ULP"），客户端 entity 的 model_t 是不完整类型，
	// 不能直接读 name；player info 的 model 就是服务端实际下发的那套
	if( lp && lp->index > 0 && lp->index < MAX_PLAYERS )
	{
		const char *mdl = gEngfuncs.PlayerInfo_ValueForKey( lp->index, "model" );

		if( mdl && mdl[0] )
		{
			char low[96];
			int i = 0;

			for( ; mdl[i] && i < (int)sizeof( low ) - 1; i++ )
				low[i] = ( mdl[i] >= 'A' && mdl[i] <= 'Z' ) ? (char)( mdl[i] + 32 ) : mdl[i];

			low[i] = 0;

			// 模型一旦拿到就以模型为准：没有 ulp 就是男角色。
			// 这里绝对不能再用 cl_character 兜底——仓库里换角色会立刻改这个 cvar，
			// 但身体模型要等下次出生/进图才换，兜底会让喊话先于身体变成女声。
			return strstr( low, "ulp" ) ? true : false;
		}
	}

	// 模型还没加载（刚连上、还没收到模型）时才退回 cvar
	const char *sel = CVAR_GET_STRING( "cl_character" );

	if( !sel || !sel[0] )
		return false;

	if( !strcmp( sel, "ulp_gr" ) || !strcmp( sel, "ulp_bl" ) || !strcmp( sel, "ulp" ) )
		return true;

	return false;
}

// 所有喊话都按性别走目录：
//   男 -> cf/male/MSG/%s
//   女 -> cf/female/MSG/%s（该文件不存在时退回男声）
// 统一走 CHAN_AUTO，不会被武器/道具音（CHAN_ITEM / CHAN_WEAPON）截断
// 和服务端投掷物喊话同规则：先确认磁盘上真有这个 wav 再播，
// 两边都没有就不播（不然会去播一个没被 precache 过的声音名，等于没声）
static bool CfVoiceFileExists( const char *gender, const char *file )
{
	char full[128];
	snprintf( full, sizeof( full ), "sound/cf/%s/MSG/%s", gender, file );

	int len = 0;
	byte *buf = gEngfuncs.COM_LoadFile( full, 5, &len );

	if( !buf || len <= 0 )
		return false;

	gEngfuncs.COM_FreeFile( buf );
	return true;
}

static void CfPlayVoiceFile( const char *file, float flVol = 1.0f )
{
	if( !file || !file[0] )
		return;

	char path[96];

	if( CfLocalIsFemale() && CfVoiceFileExists( "female", file ) )
	{
		snprintf( path, sizeof( path ), "cf/female/MSG/%s", file );
		gEngfuncs.pfnPlaySoundByNameAtPitch( path, flVol, 100 );
		return;
	}

	if( !CfVoiceFileExists( "male", file ) )
		return;

	snprintf( path, sizeof( path ), "cf/male/MSG/%s", file );
	gEngfuncs.pfnPlaySoundByNameAtPitch( path, flVol, 100 );
}

static void CfPlayVoiceFileAuto( const char *file, float flVol = 1.0f ) { CfPlayVoiceFile( file, flVol ); }

void CHudDeathNotice :: PlayKillSound( const char *file, float flVol )
{
	if( !file || !file[0] )
		return;

	char path[96];

	// firstkill 是通用音，男女共用一条，不分目录
	snprintf( path, sizeof( path ), "cf/%s", file );		// 平铺：sound/cf/firstkill.wav
	gEngfuncs.pfnPlaySoundByName( path, flVol );
}

void CHudDeathNotice :: AddKillBadge( int type, float flDur, bool bTop )
{
	if( type < 0 || type >= KB_COUNT )
		return;

	if( bTop )
	{
		// 顶部横幅：两个槽，谁先到期就顶掉谁
		int slot = 0;
		if( m_iTopBadge[0] >= 0 && gHUD.m_flTime < m_fTopBadgeStart[0] + m_fTopBadgeDur[0] )
		{
			if( m_iTopBadge[1] < 0 || gHUD.m_flTime >= m_fTopBadgeStart[1] + m_fTopBadgeDur[1] )
				slot = 1;
			else
				slot = ( m_fTopBadgeStart[0] + m_fTopBadgeDur[0] <= m_fTopBadgeStart[1] + m_fTopBadgeDur[1] ) ? 0 : 1;
		}

		m_iTopBadge[slot] = type;
		m_fTopBadgeStart[slot] = gHUD.m_flTime;
		m_fTopBadgeDur[slot] = flDur > 0.2f ? flDur : 0.2f;
	}
	else
	{
		// 底部中央：CF 风格单枚 killmark，新击杀直接覆盖旧图标
		m_iBottomBadge = type;
		m_fBottomBadgeStart = gHUD.m_flTime;
		m_fBottomBadgeDur = flDur > 0.2f ? flDur : 0.2f;
	}

	m_iFlags |= HUD_DRAW;
}

// 各类徽章的宽 / 高缩放：默认 1:1 原图，个别类型单独微调
static void KillBadgeTypeScale( int type, float &wm, float &hm )
{
	wm = hm = 1.0f;
	switch( type )
	{
	case KB_FIRSTKILL:
		// 顶部首杀横幅保持原尺寸
		wm = hm = 0.80f;
		break;
	case KB_HEADSHOT:
	case KB_HEADSHOT_GOLD:
	case KB_HEADWALLSHOT:
	case KB_HEADWALLSHOT_GOLD:
	case KB_GRENADE:
	case KB_C4:
	case KB_C4DEFUSE:
		// 爆头 / 手雷 / C4 原图按 1:1 显示（较上一版 0.80 放大约 25%）
		wm = hm = 1.00f;
		break;
	case KB_KNIFE:
		// badge_knife 原图 116×170：宽度加宽、高度稍压，再放大一档
		wm = 1.50f;
		hm = 1.20f;
		break;
	default:
		break;
	}
}


void CHudDeathNotice :: DrawKillBadges( float flTime )
{
	// 所有击杀图标统一高光半透明（约 78% 不透明度）
	const float BADGE_ALPHA_MAX = 200.0f;
	if( !cl_killbadge_style || cl_killbadge_style->value == 0 )
		return;

	// 控制台改了 cl_killbadge_set 就立刻换一套图标（下一帧生效，不用重进游戏）
	if( cl_killbadge_set )
	{
		int want = (int)cl_killbadge_set->value;

		if( want < 1 ) want = 1;

		if( want != m_iBadgeSet )
			LoadKillBadgeSet( want );
	}

	float sc = ( cl_killbadge_scale && cl_killbadge_scale->value > 0.1f ) ? cl_killbadge_scale->value : 1.0f;
	float cx = ScreenWidth * ( ( cl_killbadge_x && cl_killbadge_x->value > 0.0f ) ? cl_killbadge_x->value : 0.5f );

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );

	// 底部中央 killmark（CF 风格：单枚，保持约 1 秒后缓慢淡出）
	if( m_iBottomBadge >= 0 && m_iBottomBadge < KB_COUNT && flTime < m_fBottomBadgeStart + m_fBottomBadgeDur )
	{
		SharedTexture &tex = m_badgeTex[m_iBottomBadge];
		if( tex && tex->valid() )
		{
			float el = flTime - m_fBottomBadgeStart;
			if( el < 0.0f ) el = 0.0f;

			// 五段式：①进场放大(easeOutBack) ②回弹落定(线性) ③微震 ④满亮停留 ⑤线性淡出
			const float T_IN = 0.12f;			// 进场：0 → 峰值
			const float T_UP = 0.30f;			// 回弹落定：峰值 → 1.0
			const float T_HOLD_END = 1.25f;		// 停留到此
			const float T_FADE = 0.25f;			// 淡出时长
			const float T_END = T_HOLD_END + T_FADE;	// 1.50s 结束，硬切消失
			const float PEAK = 1.15f;			// 进场峰值 1.10~1.20 取中

			float scale = 1.0f;
			float alpha = BADGE_ALPHA_MAX;
			float dx = 0.0f, dy = 0.0f;

			if( el < T_IN )
			{
				// ① 进场放大：0 → PEAK，easeOutBack（中段轻微过冲后落回峰值）
				float t = el / T_IN;
				if( t < 0.0f ) t = 0.0f;
				float u = t - 1.0f;
				float eb = 1.0f + 2.70158f * u * u * u + 1.70158f * u * u;
				scale = PEAK * eb;
			}
			else if( el < T_UP )
			{
				// ② 回弹落定：峰值线性回落至 1.0
				float t = ( el - T_IN ) / ( T_UP - T_IN );
				scale = PEAK + ( 1.0f - PEAK ) * t;
			}
			else
			{
				scale = 1.0f;					// ④⑤ 停留与淡出期间尺寸、位置都不变
			}

			// ③ 微震：进场结束后极短时间内，3Hz 正弦，垂直为主（±5px）、水平很弱（±1.5px），振幅 (1-k) 衰减到 0
			//    相位从峰值起步（cos），保证第一帧就有位移，0.18s 内可见两次往复
			if( el >= T_IN && el < T_UP )
			{
				float k = ( el - T_IN ) / ( T_UP - T_IN );
				if( k > 1.0f ) k = 1.0f;
				float w = 1.0f - k;
				float ph = ( el - T_IN ) * 2.0f * 6.2831853f * 3.0f;
				dy = cosf( ph ) * 5.0f * w;
				dx = cosf( ph ) * 1.5f * w;
			}

			// ⑤ 淡出：回落到 1.0 的那一刻即开始渐变消失（不再满亮停留），线性渐隐到 T_END，尺寸位置不变
			if( el > T_UP )
			{
				float k = ( el - T_UP ) / ( T_END - T_UP );
				if( k > 1.0f ) k = 1.0f;
				alpha = BADGE_ALPHA_MAX * ( 1.0f - k );
			}
			if( el >= T_END )
				alpha = 0.0f;						// 到点直接消失，不留残影

			// 默认大小 = 贴图原始像素尺寸（1:1），scale cvar 仅作整体微调
			float texW = (float)tex->w(), texH = (float)tex->h();
			if( texW <= 0.0f ) texW = 158.0f;
			if( texH <= 0.0f ) texH = 158.0f;
			float wm, hm;
			KillBadgeTypeScale( m_iBottomBadge, wm, hm );
			float w = texW * sc * wm * scale;
			float h = texH * sc * hm * scale;
			float cy = ScreenHeight * ( ( cl_killbadge_y && cl_killbadge_y->value > 0.0f ) ? cl_killbadge_y->value : 0.87f );

			// 先画击杀图标本体
			if( alpha >= 1.0f )
			{
				gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, (int)alpha );
				tex->Bind();
				DrawUtils::Draw2DQuadScaled( cx - w * 0.5f + dx, cy - h * 0.5f + dy, cx + w * 0.5f + dx, cy + h * 0.5f + dy );
			}

			// 再画击杀特效帧图：图层叠在击杀图标之上（同起点、同位置、同缩放进度同步播放）
			// 贴图按原始像素 1:1 铺开，不裁到图标框里，整帧覆盖在图标上面
			if( m_iSpriteCount > 0 && alpha >= 1.0f )
			{
				const float SPRITE_FPS = 20.0f;		// 10 帧 ≈ 0.5 秒播完
				int fr = (int)( el * SPRITE_FPS );

				if( fr >= 0 && fr < m_iSpriteCount )
				{
					SharedTexture &ste = m_spriteTex[fr];

					if( ste && ste->valid() )
					{
						float sw = (float)ste->w() * sc * scale;
						float sh = (float)ste->h() * sc * scale;

						if( sw <= 0.0f ) sw = w;
						if( sh <= 0.0f ) sh = h;

						gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, (int)alpha );
						ste->Bind();
						DrawUtils::Draw2DQuadScaled( cx - sw * 0.5f + dx, cy - sh * 0.5f + dy,
						                             cx + sw * 0.5f + dx, cy + sh * 0.5f + dy );
					}
				}
			}
		}
	}

	// 连杀五角星特效（killmark/flash/1~6.tga）
	// 1 杀 → 1.tga、2 杀 → 2.tga … 5 杀 → 5.tga，6 杀及以上 → 6.tga 完整星；
	// 每次只显示当前这一张（下一张出现时上一张消失），消失比击杀图标更快
	float fdur = 1.05f;		// 五角星驻留时间（秒），比 killmark 徽章的 1.6s 更快
	if( cl_killflash && cl_killflash->value != 0 && m_iStreak >= 1 && m_bKillFlashNormal
		&& m_iBottomBadge >= 0 && flTime < m_fBottomBadgeStart + fdur )
	{
		// 五段式与击杀图标完全同步：①进场放大(easeOutBack) ②回弹落定(线性) ③微震 ④满亮停留 ⑤线性淡出
		// 时间轴按 fdur / 1.50 等比压缩，保持"星消失比图标更快"的原有口径
		float elF = flTime - m_fBottomBadgeStart;
		if( elF < 0.0f ) elF = 0.0f;

		float fts = fdur / 1.50f;					// 1.05 / 1.50 = 0.70
		const float F_T_IN = 0.12f * fts;
		const float F_T_UP = 0.30f * fts;
		const float F_T_HOLD_END = 1.25f * fts;
		const float F_T_FADE = 0.25f * fts;
		const float F_PEAK = 1.60f;						// 五角星进场峰值 1.6（比徽章的 1.15 更大）

		float fscale = 1.0f;
		float alpha = 255.0f;
		float dx = 0.0f, dy = 0.0f;

		if( elF < F_T_IN )
		{
			float t = elF / F_T_IN;
			float u = t - 1.0f;
			float eb = 1.0f + 2.70158f * u * u * u + 1.70158f * u * u;	// easeOutBack
			fscale = F_PEAK * eb;
		}
		else if( elF < F_T_UP )
		{
			float t = ( elF - F_T_IN ) / ( F_T_UP - F_T_IN );
			fscale = F_PEAK + ( 1.0f - F_PEAK ) * t;					// 峰值线性回落 1.0
		}
		else
		{
			fscale = 1.0f;
		}

		// 微震：3Hz 正弦、cos 起相，垂直为主 ±5px、水平 ±1.5px，振幅 (1-k) 衰减到 0
		if( elF >= F_T_IN && elF < F_T_UP )
		{
			float k = ( elF - F_T_IN ) / ( F_T_UP - F_T_IN );
			if( k > 1.0f ) k = 1.0f;
			float w = 1.0f - k;
			float ph = ( elF - F_T_IN ) * 2.0f * 6.2831853f * 3.0f;
			dy = cosf( ph ) * 5.0f * w;
			dx = cosf( ph ) * 1.5f * w;
		}

		// 回落到 1.0 的那一刻即开始渐变消失（不再满亮停留），线性渐隐到 fdur 结束，尺寸位置不变
		if( elF > F_T_UP )
		{
			float k = ( elF - F_T_UP ) / ( fdur - F_T_UP );
			if( k > 1.0f ) k = 1.0f;
			alpha = 255.0f * ( 1.0f - k );
		}
		if( elF >= fdur )
			alpha = 0.0f;

		float fs = ( cl_killflash_scale && cl_killflash_scale->value > 0.1f ) ? cl_killflash_scale->value : 1.0f;
		float size = 158.0f * 1.35f * fs * sc * fscale;
		float cyF = ScreenHeight * ( ( cl_killbadge_y && cl_killbadge_y->value > 0.0f ) ? cl_killbadge_y->value : 0.87f );

		if( alpha >= 1.0f )
			gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, (int)alpha );

		// 只显示当前最新点亮的一瓣：点亮下一瓣时，上一瓣消失
		int idxPetal = m_iStreak - 1;		// 1 杀 → 1.tga … 5 杀 → 5.tga
		if( idxPetal >= 6 ) idxPetal = 5;	// 6 杀及以上 → 6.tga 完整星
		if( idxPetal < 0 ) idxPetal = 0;

		SharedTexture &t = m_flashTex[idxPetal];
		if( t && t->valid() && alpha >= 1.0f )
		{
			t->Bind();
			DrawUtils::Draw2DQuadScaled( cx - size * 0.5f + dx, cyF - size * 0.5f + dy, cx + size * 0.5f + dx, cyF + size * 0.5f + dy );
		}
	}

	// 击杀横幅（FIRSTKILL / Revenge）：紧贴底部 killmark 上方，竖排居中
	{
		float baseBottomH = 158.0f * sc;	// 底部徽章按原图高度留位
		float cyBottom = ScreenHeight * ( ( cl_killbadge_y && cl_killbadge_y->value > 0.0f ) ? cl_killbadge_y->value : 0.87f );
		float extra = ( cl_killbadge_top_y && cl_killbadge_top_y->value > 0.0f ) ? cl_killbadge_top_y->value : 0.0f;
		float cyTop = cyBottom - baseBottomH * 0.5f;
		int nTop = 0;

		for( int i = 0; i < 2; i++ )
		{
			if( m_iTopBadge[i] < 0 || flTime >= m_fTopBadgeStart[i] + m_fTopBadgeDur[i] )
				continue;

			SharedTexture &tex = m_badgeTex[m_iTopBadge[i]];
			if( !tex || !tex->valid() )
				continue;

			// 与底部击杀图标完全同一套五段式：①进场放大(easeOutBack) ②回弹落定(线性) ③微震 ④落定即渐隐
			float el = flTime - m_fTopBadgeStart[i];
			if( el < 0.0f ) el = 0.0f;

			const float T_IN = 0.12f;
			const float T_UP = 0.30f;
			const float T_END = 1.50f;
			const float PEAK = 1.15f;

			float scale = 1.0f, alpha = BADGE_ALPHA_MAX;
			float dx = 0.0f, dy = 0.0f;

			if( el < T_IN )
			{
				float t = el / T_IN;
				float u = t - 1.0f;
				float eb = 1.0f + 2.70158f * u * u * u + 1.70158f * u * u;	// easeOutBack
				scale = PEAK * eb;
			}
			else if( el < T_UP )
			{
				float t = ( el - T_IN ) / ( T_UP - T_IN );
				scale = PEAK + ( 1.0f - PEAK ) * t;
			}

			if( el >= T_IN && el < T_UP )
			{
				float k = ( el - T_IN ) / ( T_UP - T_IN );
				if( k > 1.0f ) k = 1.0f;
				float w = 1.0f - k;
				float ph = ( el - T_IN ) * 2.0f * 6.2831853f * 3.0f;
				dy = cosf( ph ) * 5.0f * w;
				dx = cosf( ph ) * 1.5f * w;
			}

			if( el > T_UP )
			{
				float k = ( el - T_UP ) / ( T_END - T_UP );
				if( k > 1.0f ) k = 1.0f;
				alpha = BADGE_ALPHA_MAX * ( 1.0f - k );
			}
			if( el >= T_END || alpha < 1.0f )
				continue;

			float texW = (float)tex->w(), texH = (float)tex->h();
			if( texW <= 0.0f ) texW = 241.0f;
			if( texH <= 0.0f ) texH = 33.0f;
			float wm, hm;
			KillBadgeTypeScale( m_iTopBadge[i], wm, hm );
			float w = texW * sc * wm * scale;
			float h = texH * sc * hm * scale;
			float y = cyTop - h * 0.5f - ScreenHeight * ( 0.012f + extra ) - (float)nTop * ( h + 6.0f * sc );

			gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, (int)alpha );
			tex->Bind();
			DrawUtils::Draw2DQuadScaled( cx - w * 0.5f + dx, y - h * 0.5f + dy, cx + w * 0.5f + dx, y + h * 0.5f + dy );
			nTop++;
		}
	}

	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
}

// 提亮击杀行图标：先按普通混合不透明画一遍（定住剪影、保住实色），
// 再叠一遍低强度加法补亮度 —— 素材像素不动，也不需要把 tga 提亮
static void DrawIconBright( SharedTexture *pT, float x0, float y0, float x1, float y1 )
{
	if( !pT || !(*pT) || !(*pT)->valid() )
		return;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
	(*pT)->Bind();
	DrawUtils::Draw2DQuadScaled( x0, y0, x1, y1 );

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
	gEngfuncs.pTriAPI->Color4ub( 110, 110, 110, 255 );   // 约 +43% 亮度
	(*pT)->Bind();
	DrawUtils::Draw2DQuadScaled( x0, y0, x1, y1 );

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
}

// 读 tga 字节，测 alpha 包围盒（返回图像宽高 + 图案在画布里的位置和大小；失败返回 false）
static bool MeasureTgaInk( const char *path, int &iW, int &iH, int &iInkX, int &iInkY, int &iInkW, int &iInkH )
{
	int len = 0;
	byte *raw = path ? (byte *)gEngfuncs.COM_LoadFile( (char *)path, 5, &len ) : NULL;
	if( !raw || len < 18 )
	{
		if( raw ) gEngfuncs.COM_FreeFile( raw );
		return false;
	}

	const int idLen = raw[0];
	const int cmapType = raw[1];
	const int imgType = raw[2];
	const int w  = raw[12] | ( raw[13] << 8 );
	const int ht = raw[14] | ( raw[15] << 8 );
	const int bpp = raw[16];
	const int desc = raw[17];

	if( w <= 0 || ht <= 0 || cmapType != 0 || ( imgType != 2 && imgType != 10 ) || ( bpp != 32 && bpp != 24 ) )
	{
		gEngfuncs.COM_FreeFile( raw );
		return false;
	}

	const int bytes = bpp / 8;
	int pos = 18 + idLen;
	int minX = w, maxX = -1, minY = ht, maxY = -1;
	int x = 0, y = 0;

	for( int n = 0; n < w * ht; )
	{
		int run = 1;
		bool bRle = false;

		if( imgType == 10 )
		{
			if( pos >= len ) break;
			byte packet = raw[pos++];
			run = ( packet & 0x7f ) + 1;
			bRle = ( packet & 0x80 ) ? true : false;
		}

		if( pos + bytes * ( bRle ? 1 : run ) > len ) break;

		for( int k = 0; k < run && n < w * ht; k++, n++ )
		{
			const byte a = ( bpp == 32 ) ? raw[pos + ( bRle ? 3 : k * bytes + 3 )] : 255;
			if( a > 8 )
			{
				if( x < minX ) minX = x;
				if( x > maxX ) maxX = x;
				if( y < minY ) minY = y;
				if( y > maxY ) maxY = y;
			}
			x++;
			if( x >= w ) { x = 0; y++; }
		}

		pos += bRle ? bytes : run * bytes;
	}

	gEngfuncs.COM_FreeFile( raw );

	if( maxX < minX || maxY < minY )
		return false;

	iW = w; iH = ht;
	iInkX = minX;
	iInkY = minY;			// 文件行序（从上往下数）
	iInkW = maxX - minX + 1;
	iInkH = maxY - minY + 1;
	return true;
}

// 按"图案包围盒"贴图：把整张画布按 scale 放大，再平移到图案左上角正好落在 (x0,y0)，
// 这样 reserve = 图案宽高，画布四周的透明边只会超出到邻居的透明区域，不会再撑出空隙
// 读一张 tga 的字节测 alpha 包围盒（只读不写，素材不动）。
// 读不到文件时，用素材原始版的已知尺寸兜底：
//   2kill 49×27 / 3~6kill 48×32 / 7kill 57×32，图案都是 23px 高
static void MeasureStreakTga( int lvl, const char *path, float &gRatio, float &gFracY, float &gCY, float &gCX, float &texAsp )
{
	gRatio = ( lvl == 7 ) ? ( 50.0f / 23.0f ) : ( 49.0f / 23.0f );
	gFracY = ( lvl == 2 ) ? ( 23.0f / 27.0f ) : ( 23.0f / 32.0f );
	gCY = gFracY * 0.5f + ( lvl == 2 ? 2.0f / 27.0f : 3.0f / 32.0f );
	gCX = 0.5f;
	texAsp = ( lvl == 2 ) ? ( 49.0f / 27.0f ) : ( ( lvl == 7 ) ? ( 57.0f / 32.0f ) : ( 48.0f / 32.0f ) );

	int len = 0;
	byte *raw = path ? (byte *)gEngfuncs.COM_LoadFile( (char *)path, 5, &len ) : NULL;
	if( !raw || len < 18 )
	{
		if( raw ) gEngfuncs.COM_FreeFile( raw );
		return;
	}

	const int idLen = raw[0];
	const int cmapType = raw[1];
	const int imgType = raw[2];
	const int w  = raw[12] | ( raw[13] << 8 );
	const int ht = raw[14] | ( raw[15] << 8 );
	const int bpp = raw[16];
	const int desc = raw[17];

	if( w <= 0 || ht <= 0 || cmapType != 0 || ( imgType != 2 && imgType != 10 ) || ( bpp != 32 && bpp != 24 ) )
	{
		gEngfuncs.COM_FreeFile( raw );
		return;
	}

	const int bytes = bpp / 8;
	int pos = 18 + idLen;

	int minX = w, maxX = -1, minY = ht, maxY = -1;
	int x = 0, y = 0;

	for( int n = 0; n < w * ht; )
	{
		int run = 1;
		bool bRle = false;

		if( imgType == 10 )
		{
			if( pos >= len ) break;
			byte packet = raw[pos++];
			run = ( packet & 0x7f ) + 1;
			bRle = ( packet & 0x80 ) ? true : false;
		}

		if( pos + bytes * ( bRle ? 1 : run ) > len ) break;

		for( int k = 0; k < run; k++, n++ )
		{
			const byte a = ( bpp == 32 ) ? raw[pos + ( bRle ? 3 : k * bytes + 3 )] : 255;
			if( a > 8 )
			{
				if( x < minX ) minX = x;
				if( x > maxX ) maxX = x;
				if( y < minY ) minY = y;
				if( y > maxY ) maxY = y;
			}
			x++;
			if( x >= w ) { x = 0; y++; }
		}

		pos += bRle ? bytes : run * bytes;
	}

	gEngfuncs.COM_FreeFile( raw );

	if( maxX < minX || maxY < minY )
		return;

	const int gw = maxX - minX + 1;
	const int gh = maxY - minY + 1;

	int top = minY, bot = maxY;
	if( !( desc & 0x20 ) )
	{
		top = ht - 1 - maxY;
		bot = ht - 1 - minY;
	}

	texAsp = (float)w / (float)ht;
	gRatio = (float)gw / (float)gh;
	gFracY = (float)gh / (float)ht;
	gCY    = ( (float)top + (float)( bot - top + 1 ) * 0.5f ) / (float)ht;
	gCX    = ( (float)minX + (float)gw * 0.5f ) / (float)w;
}

// 载入连杀徽章：优先 gfx/vgui/death/streak<N>.tga，拿不到再退回老的 <N>kill.tga
void CHudDeathNotice :: LoadKillStreakTex( void )
{
	for( int i = 0; i < 6; i++ )
	{
		m_streakGlyphRatio[i] = 49.0f / 24.0f;
		m_streakGlyphFracY[i] = 1.0f;
		m_streakGlyphCY[i] = 0.5f;
		m_streakGlyphCX[i] = 0.5f;
		m_streakTexAspect[i] = 49.0f / 24.0f;

		if( m_streakTex[i] && m_streakTex[i]->valid() )
			continue;

		char path[128];
		snprintf( path, sizeof( path ), "gfx/vgui/death/streak%d.tga", i + 2 );
		if( !R_InitTexture( m_streakTex[i], path ) )
		{
			std::string low = path;
			for( size_t k = 0; k < low.size(); k++ )
				low[k] = (char)tolower( low[k] );
			if( !R_InitTexture( m_streakTex[i], low.c_str() ) )
			{
				// 兜底：老文件名
				snprintf( path, sizeof( path ), "gfx/vgui/death/%dkill.tga", i + 2 );
				if( !R_InitTexture( m_streakTex[i], path ) )
				{
					std::string low2 = path;
					for( size_t k = 0; k < low2.size(); k++ )
						low2[k] = (char)tolower( low2[k] );
					if( !R_InitTexture( m_streakTex[i], low2.c_str() ) )
						continue;
					strncpy( path, low2.c_str(), sizeof( path ) - 1 );
					path[sizeof( path ) - 1] = 0;
				}
			}
			else
			{
				strncpy( path, low.c_str(), sizeof( path ) - 1 );
				path[sizeof( path ) - 1] = 0;
			}
		}

		// 载入成功后只记贴图本身的宽高比（不读字节、不改素材）
		// 载入成功后量一遍图案包围盒（读不到就用素材原始尺寸兜底）
		MeasureStreakTga( i + 2, path, m_streakGlyphRatio[i], m_streakGlyphFracY[i],
			m_streakGlyphCY[i], m_streakGlyphCX[i], m_streakTexAspect[i] );
		// 以真正载入的那张贴图的宽高比为准（磁盘上可能还有旧版 48×32 的同名文件，
		// 若沿用文件测出来的比例，贴图就会被横向拉扁 —— 3~6kill 变扁就是这个原因）
		if( m_streakTex[i] && m_streakTex[i]->valid() && m_streakTex[i]->h() > 0 )
		{
			m_streakTexAspect[i] = (float)m_streakTex[i]->w() / (float)m_streakTex[i]->h();
			// 素材已裁透明边，图案基本占满画布，不再做"图案高度归一"的放大
			m_streakGlyphFracY[i] = 1.0f;
			m_streakGlyphCY[i] = 0.5f;
		}
		if( m_streakGlyphFracY[i] < 0.05f ) m_streakGlyphFracY[i] = 1.0f;
	}
}

// gfx/vgui/death/<d_xxx>.tga 的懒加载缓存：击杀行里的武器图形改用它，
// 不再用 CS1.6 的 d_xxx 精灵图（.spr）
namespace
{
using cl::MCFG_Str;

static void DeathIconName( const char *pszName, char *pszOut, int iOut );
SharedTexture *DeathWeaponTexRaw( const char *name );

struct DWeaponTexSlot
{
	char			name[32];
	SharedTexture	tex;
	int				iInkX, iInkY, iInkW, iInkH;	// 图案在画布里的位置/大小（裁掉透明边）
};

static const int kMaxDWeaponTex = 192;	// 武器图 98 + SHOT 素材 21 + 余量，绝不能互相顶掉（顶掉就会串图）
DWeaponTexSlot s_dwTex[kMaxDWeaponTex];
static int s_dwTexNext = 0;

// 击杀行武器图：名字只认 scripts/weapon_<武器>.txt 的 DeathIcon（可带/不带 .tga），
// 没写就是没有图（cpp 不给默认文件名），由上层回落到 SHOT_SKULL
static void DeathIconName( const char *pszName, char *pszOut, int iOut )
{
	pszOut[0] = 0;
	if( !pszName || !pszName[0] )
		return;

	// 事件图标（SHOT_*）不查 txt，直接用名字
	if( !strncmp( pszName, "SHOT_", 5 ) )
	{
		snprintf( pszOut, iOut, "%s", pszName );
		return;
	}

	const char *pszTok = pszName;
	if( pszTok[0] == 'd' && pszTok[1] == '_' )
		pszTok += 2;

	char szCfg[64];
	snprintf( szCfg, sizeof( szCfg ), "weapon_%s", pszTok );

	const char *pszCfgIcon = MCFG_Str( szCfg, "DeathIcon", "" );
	if( pszCfgIcon && pszCfgIcon[0] )
	{
		snprintf( pszOut, iOut, "%s", pszCfgIcon );
		// 允许写成 "d_m4a1.tga"
		int iLen = (int)strlen( pszOut );
		if( iLen > 4 && !strcmp( pszOut + iLen - 4, ".tga" ) )
			pszOut[iLen - 4] = 0;
		return;
	}

	snprintf( pszOut, iOut, "%s", pszName );
}

SharedTexture *DeathWeaponTex( const char *name )
{
	if( !name || !name[0] )
		return NULL;

	char szIcon[64];
	DeathIconName( name, szIcon, sizeof( szIcon ) );
	if( !szIcon[0] )
		return NULL;

	return DeathWeaponTexRaw( szIcon );
}

SharedTexture *DeathWeaponTexRaw( const char *name )
{
	if( !name || !name[0] )
		return NULL;

	for( int k = 0; k < kMaxDWeaponTex; k++ )
	{
		if( s_dwTex[k].name[0] && !strcmp( s_dwTex[k].name, name ) )
			return ( s_dwTex[k].tex && s_dwTex[k].tex->valid() ) ? &s_dwTex[k].tex : NULL;
	}

	int slot = -1;
	for( int k = 0; k < kMaxDWeaponTex; k++ )
	{
		if( !s_dwTex[k].name[0] )
		{
			slot = k;
			break;
		}
	}
	// 理论上 192 个名字足够；万一还是满了，按轮转覆盖。覆盖前必须把旧贴图指针清掉，
	// 否则 R_InitTexture 只在空指针时才加载 → 会继续用上一把枪的图（这就是"串图"的来源）
	if( slot < 0 )
	{
		slot = s_dwTexNext % kMaxDWeaponTex;
		s_dwTexNext++;
	}

	s_dwTex[slot].tex.reset();
	s_dwTex[slot].name[0] = 0;

	snprintf( s_dwTex[slot].name, sizeof( s_dwTex[slot].name ), "%s", name );

	char path[128];
	snprintf( path, sizeof( path ), "gfx/vgui/death/%s.tga", name );

	if( !R_InitTexture( s_dwTex[slot].tex, path ) )
	{
		std::string low = path;
		for( size_t k = 0; k < low.size(); k++ )
			low[k] = (char)tolower( low[k] );
		R_InitTexture( s_dwTex[slot].tex, low.c_str() );
	}

	if( !s_dwTex[slot].tex || !s_dwTex[slot].tex->valid() )
	{
		s_dwTex[slot].tex.reset();
		s_dwTex[slot].name[0] = 0;
		return NULL;
	}

	// 量图案包围盒（设备上可能还留着 128×32 的未裁版素材，Layout 必须只按图案宽高算）
	{
		int iW = 0, iH = 0;
		if( MeasureTgaInk( path, iW, iH, s_dwTex[slot].iInkX, s_dwTex[slot].iInkY, s_dwTex[slot].iInkW, s_dwTex[slot].iInkH ) )
		{
			// 用引擎真正载入的尺寸兜底（文件与贴图尺寸不一致时以贴图为准的边界）
			if( iW != s_dwTex[slot].tex->w() || iH != s_dwTex[slot].tex->h() )
			{
				s_dwTex[slot].iInkX = 0;
				s_dwTex[slot].iInkY = 0;
				s_dwTex[slot].iInkW = s_dwTex[slot].tex->w();
				s_dwTex[slot].iInkH = s_dwTex[slot].tex->h();
			}
		}
		else
		{
			s_dwTex[slot].iInkX = 0;
			s_dwTex[slot].iInkY = 0;
			s_dwTex[slot].iInkW = s_dwTex[slot].tex->w();
			s_dwTex[slot].iInkH = s_dwTex[slot].tex->h();
		}
	}

	return &s_dwTex[slot].tex;
}
}

// 给定贴图，从槽位缓存里查它的图案包围盒；查不到就当成"满画布"
static void TexInkInfo( SharedTexture *pT, int &ix, int &iy, int &iw, int &ih )
{
	ix = iy = 0; iw = ih = 0;
	if( !pT || !(*pT) || (*pT)->h() <= 0 )
		return;

	for( int k = 0; k < kMaxDWeaponTex; k++ )
	{
		if( &s_dwTex[k].tex == pT )
		{
			ix = s_dwTex[k].iInkX;
			iy = s_dwTex[k].iInkY;
			iw = s_dwTex[k].iInkW;
			ih = s_dwTex[k].iInkH;
			if( iw <= 0 || ih <= 0 )
			{
				ix = iy = 0;
				iw = (*pT)->w();
				ih = (*pT)->h();
			}
			return;
		}
	}

	ix = iy = 0;
	iw = (*pT)->w();
	ih = (*pT)->h();
}

static void DrawTexByInk( SharedTexture *pT, int iInkX, int iInkY, int iInkW, int iInkH,
	float x0, float y0, float scale )
{
	if( !pT || !(*pT) || !(*pT)->valid() || (*pT)->h() <= 0 )
		return;

	const int tw = (*pT)->w();
	const int th = (*pT)->h();
	if( tw <= 0 || th <= 0 )
		return;

	const float qx0 = x0 - (float)iInkX * scale;
	const float qy0 = y0 - (float)iInkY * scale;
	const float qx1 = qx0 + (float)tw * scale;
	const float qy1 = qy0 + (float)th * scale;

	(void)iInkW; (void)iInkH;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
	(*pT)->Bind();
	DrawUtils::Draw2DQuadScaled( qx0, qy0, qx1, qy1 );

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
	gEngfuncs.pTriAPI->Color4ub( 110, 110, 110, 255 );
	(*pT)->Bind();
	DrawUtils::Draw2DQuadScaled( qx0, qy0, qx1, qy1 );

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
}


// —— android 版击杀行名字：用移动端缩放字符接口按任意倍率画（控制台字体只有 0/1/2 三档，不够大）——
static bool FeedScaledText( void )
{
	return ( g_iMobileAPIVersion && gMobileAPI.pfnDrawScaledCharacter ) ? true : false;
}

// 引擎的 pfnDrawScaledCharacter 内部会把坐标/宽高都乘 hud_scale（本机约 4.37），
// 所以这里统一换算：外部给屏幕像素，内部按 /hs 传坐标、按 *hs 累加推进
static float FeedHS( void )
{
	float flHS = gHUD.m_flScale;
	return ( flHS > 0.01f ) ? flHS : 1.0f;
}

// 布局坐标一律用「虚拟分辨率」像素（= ScreenWidth/ScreenHeight，本机 1722x795）。
static int FeedTextLen( const char *szText, float flScale )
{
	if( !szText ) return 0;

	float flHS = FeedHS();
	float fLen = 0.0f;
	for( const unsigned char *p = (const unsigned char *)szText; *p; p++ )
		fLen += (float)gHUD.GetCharWidth( *p ) * flScale * flHS;

	return (int)( fLen + 0.5f );
}

static int DrawFeedText( int x, int y, const char *szText, int r, int g, int b, float flScale )
{
	if( !szText || !*szText ) return x;

	float flHS = FeedHS();
	float fX = 0.0f;

	for( const unsigned char *p = (const unsigned char *)szText; *p; p++ )
	{
		int iAdv = gMobileAPI.pfnDrawScaledCharacter( (int)( ( x + fX ) / flHS ), (int)( y / flHS ), *p, r, g, b, flScale );
		if( iAdv <= 0 )
			iAdv = (int)( (float)gHUD.GetCharWidth( *p ) * flScale * flHS + 0.5f );
		fX += (float)iAdv;
	}

	return x + (int)( fX + 0.5f );
}

int CHudDeathNotice :: Draw( float flTime )
{
	int x, y, r, g, b, i;

	// 新 HUD（android_hud=1）才画 CrossStrike 击杀反馈；关闭后只用 1.6 原版击杀通知
	const bool bNewHud = ( gHUD.m_androidhud && gHUD.m_androidhud->value != 0 );

	if( bNewHud )
	{
		// CrossStrike 风格击杀图标队列（屏幕右侧 10 格）
		DrawKillmarkQueue();

		// CrossStrike 击杀徽章反馈（killmark/1）
		DrawKillBadges( flTime );
	}

	// 被击杀提示：在击杀者头顶绘制 killer.tga（世界坐标投影，隔墙也可见）
	if( bNewHud && m_bKillerShow && m_iKillerIdx > 0 && flTime < m_flKillerShowTime + 3.0f
		&& m_killerTex && m_killerTex->valid() )
	{
		cl_entity_t *pKillerEnt = gEngfuncs.GetEntityByIndex( m_iKillerIdx );
		if( pKillerEnt )
		{
			float org[3];
			org[0] = pKillerEnt->origin[0];
			org[1] = pKillerEnt->origin[1];
			org[2] = pKillerEnt->origin[2] + 30.0f;	// 玩家原点在脚底，贴着目标头顶

			float scr[4];
			// TriAPI 暴露的 WorldToScreen 就是 R_WorldToScreen：输出归一化坐标，返回 1 = 在背后
			if( !gEngfuncs.pTriAPI->WorldToScreen( org, scr ) )
			{
				scr[0] = XPROJECT( scr[0] );
				scr[1] = YPROJECT( scr[1] );

				if( scr[0] > -120.0f && scr[0] < (float)ScreenWidth + 120.0f
					&& scr[1] > -120.0f && scr[1] < (float)ScreenHeight + 120.0f )
				{
					float t = flTime - m_flKillerShowTime;
					float alpha = 255.0f;
					if( t > 2.40f )
					{
						alpha = 255.0f * ( 1.0f - ( t - 2.40f ) / 0.60f );
						if( alpha < 0.0f ) alpha = 0.0f;
					}
					float bsc = ( cl_killbadge_scale && cl_killbadge_scale->value > 0.0f ) ? cl_killbadge_scale->value : 1.0f;
					// 贴图是横向的 KILLER 文字条：高度给 24px，宽度按贴图真实比例算
					float kh = 50.0f * bsc;
					float kr = ( m_killerTex->h() > 0 ) ? (float)m_killerTex->w() / (float)m_killerTex->h() : 3.5f;
					float kw = kh * kr;
					gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
					gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, (int)alpha );
					m_killerTex->Bind();
					// 底边贴着目标头顶上方一点，水平居中
					DrawUtils::Draw2DQuadScaled( scr[0] - kw * 0.5f, scr[1] - kh - 2.0f * bsc,
						scr[0] + kw * 0.5f, scr[1] - 2.0f * bsc );
				}
			}
		}
	}


	for( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if ( rgDeathNoticeList[i].iId == 0 )
			break;  // we've gone through them all

		if ( rgDeathNoticeList[i].flDisplayTime < flTime )
		{ // display time has expired
			// remove the current item from the list
			memmove( &rgDeathNoticeList[i], &rgDeathNoticeList[i+1], sizeof(DeathNoticeItem) * (MAX_DEATHNOTICES - i) );
			i--;  // continue on the next item;  stop the counter getting incremented
			continue;
		}

		rgDeathNoticeList[i].flDisplayTime = min( rgDeathNoticeList[i].flDisplayTime, flTime + DEATHNOTICE_DISPLAY_TIME );

		// Hide when scoreboard drawing. It will break triapi
		//if ( gViewPort && gViewPort->AllowedToPrintText() )
		//if ( !gHUD.m_iNoConsolePrint )
		{
			// Draw the death notice
			// android_hud=1 → CrossStrike/逆向坐标版（tga 图标、方框 W、行距 95、右边界 ScreenW-20）
			// android_hud=0 → 退回 CS1.6 原版（spr 图标、行距 20、右边界 ScreenW-YRES(5)*3）
			float ds, flWBox, flPitch, flRPad;
			float flGapW, flGapI, flGapP;
			float flBgTop, flBgBot;
			int   iTextY;

			if( bNewHud )
			{
				// —— 逆向坐标体系（libclient.so: CHudDeathNotice::Draw @ 0x31da04）——
				float flDfK = ( cl_deathfeed_size && cl_deathfeed_size->value > 0.05f ) ? cl_deathfeed_size->value : 1.0f;

				// 跟随 hud_scale：以本分辨率默认 hud_scale（max(W,H)/640）为 1 倍基准
				float flHudRef = ( (float)( ( ScreenWidth > ScreenHeight ) ? ScreenWidth : ScreenHeight ) ) / 640.0f;
				float flHudK = ( flHudRef > 0.01f && gHUD.m_flScale > 0.01f ) ? ( gHUD.m_flScale / flHudRef ) : 1.0f;

				ds = ( (float)ScreenHeight / 1080.0f ) * flDfK * flHudK;   // 1080 基准的设计单位 × hud_scale
				flWBox = 50.0f * ds;
				flPitch = 95.0f * ds;
				flRPad = 20.0f * ds;
				flGapW = 10.0f * ds;
				flGapI = 2.0f * ds;
				flGapP = 7.0f * ds;

				if( !g_iUser1 )
					y = YRES(DEATHNOTICE_TOP) + (int)( 50.0f * ds + 0.5f ) + (int)( flPitch * i + 0.5f );
				else
					y = ScreenHeight / 5 + (int)( flPitch * i + 0.5f );

				flBgTop = (float)y - 2.0f * ds;
				flBgBot = (float)y + flWBox + 6.0f * ds;
				iTextY = y + (int)( ( flWBox - 16.0f ) * 0.5f + 0.5f );   // 名字在图标行内垂直居中
			}
			else
			{
				ds = 0.0f;
				flWBox = 16.0f;
				flPitch = 20.0f;
				flRPad = (float)( YRES(5) * 3 );
				flGapW = flGapI = flGapP = 0.0f;

				y = ( g_iUser1 ? ( ScreenHeight / 5 + 2 ) : ( YRES(DEATHNOTICE_TOP) + 2 ) ) + (int)( flPitch * i );

				flBgTop = (float)y;
				flBgBot = (float)y + 16.0f;
				iTextY = y;
			}

			// android 版名字用缩放字符接口画：字高取行高的 0.55（约 33px），比控制台字体大一倍多
			float flTextScale = 1.0f;
			bool bScaleText = ( bNewHud && FeedScaledText() );
			if( bScaleText )
			{
				float flCharH = (float)gHUD.GetCharHeight();
				if( flCharH < 1.0f ) flCharH = 16.0f;

				float flHS = FeedHS();
				flTextScale = ( flWBox * 0.55f ) / ( flCharH * flHS );   // 目标字高 = 行高 0.55   // 目标字高 = 行高 0.55
				float flDrawnH = flCharH * flTextScale * flHS;
				iTextY = y + (int)( ( flWBox - flDrawnH ) * 0.5f + 0.5f );
			}

			int id = (rgDeathNoticeList[i].iId == -1) ? m_HUD_d_skull : rgDeathNoticeList[i].iId;

			// 武器图形：gfx/vgui/death/d_<武器>.tga（高度统一为 W）
			// 爆头 headshot.tga、穿墙 bullet_penetration.tga 拉到 W×W 方框；CS1.6 原版走 spr
			// —— CF 右上角击杀提示素材（统一 128×32 画布，已裁透明边）——
			// 所有图标都按「32 高的画布基准」缩放：图案本身的大小/比例直接来自素材，不再逐个凑
			float flIconScale = flWBox / 32.0f;
			float flIconGap   = 2.0f * ds;

			SharedTexture *pWIcon = bNewHud ? DeathWeaponTex( rgDeathNoticeList[i].szWeapon ) : NULL;

			// 自杀：图标位一律换成 SHOT_SKULL（不再显示武器图，也不掺爆头/穿墙标记）
			if( bNewHud && rgDeathNoticeList[i].bSuicide )
				pWIcon = DeathWeaponTex( "SHOT_SKULL" );

			// 器材缺图（如 d_worldspawn）回退到髁鼓，别留一个空位又打一堆警告
			if( bNewHud && !pWIcon )
				pWIcon = DeathWeaponTex( "SHOT_SKULL" );

			// 状态图标（左→右）：快狙 / 爆头(单/穿墙合体) —— 穿墙+爆头用 SHOT_WALL_HEAD 一张出
			const char *szStatName[6] = { NULL, NULL, NULL, NULL, NULL, NULL };
			SharedTexture *pStatTex[6] = { NULL, NULL, NULL, NULL, NULL, NULL };
			int iStatCount = 0;

			if( bNewHud && !rgDeathNoticeList[i].bSuicide )
			{
				if( rgDeathNoticeList[i].bQuickScope )
					szStatName[iStatCount++] = "SHOT_QUICKZOOMKILL";
				else if( rgDeathNoticeList[i].bNoScope )
					szStatName[iStatCount++] = "SHOT_NOZOOMKILL";

				if( rgDeathNoticeList[i].bJumpKill )
					szStatName[iStatCount++] = "SHOT_JUMPKILL";

				if( rgDeathNoticeList[i].bSmokeKill )
					szStatName[iStatCount++] = "SHOT_SMOKEKILL";

				if( rgDeathNoticeList[i].bFlashKill )
					szStatName[iStatCount++] = "SHOT_FLASHBANGKILL";

				if( rgDeathNoticeList[i].iHeadShotId && rgDeathNoticeList[i].bWallshot )
					szStatName[iStatCount++] = rgDeathNoticeList[i].bGoldHead ? "SHOT_WALL_GOLDHEAD" : "SHOT_WALL_HEAD";
				else if( rgDeathNoticeList[i].iHeadShotId )
					szStatName[iStatCount++] = rgDeathNoticeList[i].bGoldHead ? "SHOT_GOLDHEAD" : "SHOT_HEAD";
				else if( rgDeathNoticeList[i].bWallshot )
					szStatName[iStatCount++] = "SHOT_WALL";

				for( int k = 0; k < iStatCount; k++ )
					pStatTex[k] = DeathWeaponTex( szStatName[k] );
			}

			// 武器：d_<武器>.tga（同样按 32 画布基准；素材是 128×32 裁出来的，比例天然一致）
			int iIWX = 0, iIWY = 0, iIWW = 0, iIWH = 0;
			if( pWIcon && (*pWIcon)->h() > 0 )
				TexInkInfo( pWIcon, iIWX, iIWY, iIWW, iIWH );

			float flWIconH = ( pWIcon && (*pWIcon)->h() > 0 ) ? ( (float)iIWH * flIconScale ) : 0.0f;
			float flWIconDrawW = ( pWIcon && (*pWIcon)->h() > 0 )
				? ( (float)iIWW * flIconScale )
				: (float)( gHUD.GetSpriteRect(id).right - gHUD.GetSpriteRect(id).left );
			if( flWIconH <= 0.0f ) flWIconH = flWBox;

			// 连杀徽章：SHOT_MULTIKILL2..6，7 以上用 SHOT_MULTIKILLMAX
			int iStreakLvl = rgDeathNoticeList[i].iStreakLevel;
			bool bStreakOn = ( bNewHud && iStreakLvl >= 2
				&& cl_killstreak_style && cl_killstreak_style->value != 0.0f );

			float flStkScale = ( cl_killstreak_scale && cl_killstreak_scale->value > 0.1f ) ? cl_killstreak_scale->value : 1.0f;
			SharedTexture *pStkTex = NULL;
			float flStkW = 0.0f, flStkH = 0.0f;

			if( bStreakOn )
			{
				char name[32];
				if( iStreakLvl <= 6 ) snprintf( name, sizeof( name ), "SHOT_MULTIKILL%d", iStreakLvl );
				else snprintf( name, sizeof( name ), "SHOT_MULTIKILLMAX" );

				pStkTex = DeathWeaponTex( name );
				if( pStkTex && (*pStkTex)->h() > 0 )
				{
					int ix = 0, iy = 0, iw = 0, ih = 0;
					TexInkInfo( pStkTex, ix, iy, iw, ih );
					flStkH = (float)ih * flIconScale * flStkScale;
					flStkW = (float)iw * flIconScale * flStkScale;
				}
			}

			int iStkIconW  = bStreakOn ? (int)( flStkW + flIconGap + 0.5f ) : 0;
			int iWIconW    = (int)( flWIconDrawW + flIconGap + 0.5f );

			int iStatW[6] = { 0, 0, 0, 0, 0, 0 };
			for( int k = 0; k < iStatCount; k++ )
			{
				if( pStatTex[k] && (*pStatTex[k])->h() > 0 )
				{
					int ix = 0, iy = 0, iw = 0, ih = 0;
					TexInkInfo( pStatTex[k], ix, iy, iw, ih );
					iStatW[k] = (int)( (float)iw * flIconScale + flIconGap + 0.5f );
				}
			}

			int iVictimLen = bScaleText ? FeedTextLen( rgDeathNoticeList[i].szVictim, flTextScale )
				: DrawUtils::ConsoleStringLen( rgDeathNoticeList[i].szVictim );

			int iKillerLen = bScaleText ? FeedTextLen( rgDeathNoticeList[i].szKiller, flTextScale )
				: DrawUtils::ConsoleStringLen( rgDeathNoticeList[i].szKiller );
			int iKillerW = rgDeathNoticeList[i].bSuicide ? 0 : ( 5 + iKillerLen );

			// 整行从右往左排：连杀徽章 → 状态图标 → 杀人者 → 武器 → 被杀者
			int iStatTotal = 0;
			for( int k = 0; k < iStatCount; k++ ) iStatTotal += iStatW[k];

			x = ScreenWidth - iVictimLen - iWIconW - iKillerW - iStatTotal - iStkIconW - (int)( flRPad + 0.5f );

			int xMin = x, xOffset = 3;

			gEngfuncs.pTriAPI->RenderMode(kRenderTransTexture);
			gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);

			SharedTexture (*DrawBg)[3] = nullptr;
			switch (rgDeathNoticeList[i].DrawBg)
			{
			case DB_KILL:
				DrawBg = &m_killBg; break;
			case DB_DEATH:
				DrawBg = &m_deathBg; break;
			default:
			{
				if (gHUD.m_csgohud->value)
				{
					DrawBg = &m_defaultBg; break;
				}
				else
				{
					DrawBg = nullptr; break;
				}
			}
			}

			// 连杀徽章（SHOT_MULTIKILL2..6 / MAX）：竖向按画布居中对齐到行心
			if( bStreakOn )
			{
				if( pStkTex && (*pStkTex)->valid() && (*pStkTex)->h() > 0 )
				{
					int ix = 0, iy = 0, iw = 0, ih = 0;
					TexInkInfo( pStkTex, ix, iy, iw, ih );
					DrawTexByInk( pStkTex, ix, iy, iw, ih,
						(float)x, (float)y + ( flWBox - flStkH ) * 0.5f + flWBox * 0.30f, flIconScale * flStkScale );
				}

				x += iStkIconW;
			}

			// 状态图标（快狙 / 爆头 / 穿墙 / 穿墙爆头）：同一画布基准，竖向居中
			for( int k = 0; k < iStatCount; k++ )
			{
				SharedTexture *pTex = pStatTex[k];
				if( !pTex || !(*pTex) || !(*pTex)->valid() || (*pTex)->h() <= 0 )
				{
					x += iStatW[k];
					continue;
				}

				int ix = 0, iy = 0, iw = 0, ih = 0;
				TexInkInfo( pTex, ix, iy, iw, ih );
				float flH = (float)ih * flIconScale;
				DrawTexByInk( pTex, ix, iy, iw, ih,
					(float)x, (float)y + ( flWBox - flH ) * 0.5f, flIconScale );

				x += iStatW[k];
			}

			if ( !rgDeathNoticeList[i].bSuicide )
			{
				// Draw killers name（紧接在爆头图标右侧）
				if ( rgDeathNoticeList[i].KillerColor )
					DrawUtils::SetConsoleTextColor( rgDeathNoticeList[i].KillerColor[0], rgDeathNoticeList[i].KillerColor[1], rgDeathNoticeList[i].KillerColor[2] );

				if( bScaleText )
				{
					int kr = 255, kg = 255, kb = 255;
					if( rgDeathNoticeList[i].KillerColor )
					{
						kr = (int)( rgDeathNoticeList[i].KillerColor[0] * 255.0f );
						kg = (int)( rgDeathNoticeList[i].KillerColor[1] * 255.0f );
						kb = (int)( rgDeathNoticeList[i].KillerColor[2] * 255.0f );
					}
					x = DrawFeedText( x, iTextY, rgDeathNoticeList[i].szKiller, kr, kg, kb, flTextScale );
				}
				else
				{
					x = DrawUtils::DrawConsoleString( x, iTextY, rgDeathNoticeList[i].szKiller );
				}
				x += 5;   // 与爆头/穿墙之间留 5px（原逻辑）
			}


			r = 255;  g = 80;	b = 0;
			if ( rgDeathNoticeList[i].bTeamKill )
			{
				r = 10;	g = 240; b = 10;  // display it in sickly green
			}

			// Draw death weapon：优先画 gfx/vgui/death/d_xxx.tga（缺图才回落到精灵图）
			if( pWIcon && (*pWIcon) && (*pWIcon)->valid() && (*pWIcon)->h() > 0 )
			{
				float flTop = (float)y + ( flWBox - flWIconH ) * 0.5f;

				DrawTexByInk( pWIcon, iIWX, iIWY, iIWW, iIWH, (float)x, flTop, flIconScale );
			}
			else
			{
				SPR_Set( gHUD.GetSprite(id), r, g, b );
				SPR_DrawAdditive( 0, x, y, &gHUD.GetSpriteRect(id) );
			}

			x += iWIconW;

			// Draw victims name (if it was a player that was killed)
			if (!rgDeathNoticeList[i].bNonPlayerKill)
			{
				if ( rgDeathNoticeList[i].VictimColor )
					DrawUtils::SetConsoleTextColor( rgDeathNoticeList[i].VictimColor[0], rgDeathNoticeList[i].VictimColor[1], rgDeathNoticeList[i].VictimColor[2] );

				if( bScaleText )
				{
					int vr = 255, vg = 255, vb = 255;
					if( rgDeathNoticeList[i].VictimColor )
					{
						vr = (int)( rgDeathNoticeList[i].VictimColor[0] * 255.0f );
						vg = (int)( rgDeathNoticeList[i].VictimColor[1] * 255.0f );
						vb = (int)( rgDeathNoticeList[i].VictimColor[2] * 255.0f );
					}
					x = DrawFeedText( x, iTextY, rgDeathNoticeList[i].szVictim, vr, vg, vb, flTextScale );
				}
				else
				{
					x = DrawUtils::DrawConsoleString( x, iTextY, rgDeathNoticeList[i].szVictim );
				}
			}

		}
	}

	if (m_showKill)
	{
		m_killEffectTime = min(m_killEffectTime, gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME);

		if (gHUD.m_flTime < m_killEffectTime)
		{
			int r = 255, g = 255, b = 255;
			float alpha = (m_killEffectTime - gHUD.m_flTime) / KILLEFFECT_DISPLAY_TIME;
			int numIndex = -1;

			if (alpha > 0)
			{
				r *= alpha;
				g *= alpha;
				b *= alpha;

				switch (m_multiKills)
				{
				case 1:
				{
					numIndex = m_KM_Number0;
					break;
				}

				case 2:
				{
					numIndex = m_KM_Number1;
					break;
				}

				case 3:
				{
					numIndex = m_KM_Number2;
					break;
				}

				case 4:
				{
					numIndex = m_KM_Number3;
					break;
				}
				}

				if (numIndex != -1)
				{
					int numWidth, numHeight;
					int textWidth, textHeight;
					int iconWidth, iconHeight;

					numWidth = gHUD.GetSpriteRect(numIndex).right - gHUD.GetSpriteRect(numIndex).left;
					numHeight = gHUD.GetSpriteRect(numIndex).bottom - gHUD.GetSpriteRect(numIndex).top;
					textWidth = gHUD.GetSpriteRect(m_KM_KillText).right - gHUD.GetSpriteRect(m_KM_KillText).left;
					textHeight = gHUD.GetSpriteRect(m_KM_KillText).bottom - gHUD.GetSpriteRect(m_KM_KillText).top;
					iconWidth = gHUD.GetSpriteRect(m_KM_Icon_Head).right - gHUD.GetSpriteRect(m_KM_Icon_Head).left;
					iconHeight = gHUD.GetSpriteRect(m_KM_Icon_Head).bottom - gHUD.GetSpriteRect(m_KM_Icon_Head).top;

					if (m_multiKills == 1)
						numWidth += 10;

					y = (25.0 * 0.01 * ScreenHeight) - (iconHeight + textHeight) * 0.5;
					x = (50.0 * 0.01 * ScreenWidth) - (numHeight + textWidth) * 0.5;

					SPR_Set(gHUD.GetSprite(numIndex), r, g, b);
					SPR_DrawAdditive(0, x, y - (gHUD.GetSpriteRect(numIndex).bottom + gHUD.GetSpriteRect(m_KM_KillText).top - gHUD.GetSpriteRect(m_KM_KillText).bottom - gHUD.GetSpriteRect(numIndex).top) * 0.6, &gHUD.GetSpriteRect(numIndex));

					SPR_Set(gHUD.GetSprite(m_KM_KillText), r, g, b);
					SPR_DrawAdditive(0, x + numWidth, y, &gHUD.GetSpriteRect(m_KM_KillText));

					x = (50.0 * 0.01 * ScreenWidth) - (iconWidth) * 0.5;
					y = y + textHeight;

					m_killIconTime = min(m_killIconTime, gHUD.m_flTime + KILLICON_DISPLAY_TIME);

					if (m_showIcon)
					{
						alpha = (m_killIconTime - gHUD.m_flTime) / KILLICON_DISPLAY_TIME;

						if (alpha > 0)
						{
							r *= alpha;
							g *= alpha;
							b *= alpha;

							switch (m_iconIndex)
							{
							case 1:
							{
								SPR_Set(gHUD.GetSprite(m_KM_Icon_Head), r, g, b);
								SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_KM_Icon_Head));
								break;
							}

							case 2:
							{
								SPR_Set(gHUD.GetSprite(m_KM_Icon_Knife), r, g, b);
								SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_KM_Icon_Knife));
								break;
							}

							case 3:
							{
								SPR_Set(gHUD.GetSprite(m_KM_Icon_Frag), r, g, b);
								SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_KM_Icon_Frag));
								break;
							}
							}
						}
					}
				}
			}
		}
		else
		{
			m_showKill = false;
			m_showIcon = false;
		}
	}

	bool bBadgeAlive = ( m_iBottomBadge >= 0 && gHUD.m_flTime < m_fBottomBadgeStart + m_fBottomBadgeDur )
		|| ( m_bKillerShow && gHUD.m_flTime < m_flKillerShowTime + 3.0f )
		|| ( m_iTopBadge[0] >= 0 && gHUD.m_flTime < m_fTopBadgeStart[0] + m_fTopBadgeDur[0] )
		|| ( m_iTopBadge[1] >= 0 && gHUD.m_flTime < m_fTopBadgeStart[1] + m_fTopBadgeDur[1] );

	if( i == 0 && m_iKillIconNum == 0 && !bBadgeAlive )
		m_iFlags &= ~HUD_DRAW; // disable hud item

	return 1;
}


// CF 语音喊话（服务端发给本人）：1=手雷 2=闪光 3=烟 10=回合胜 11=回合负 12=平局
int CHudDeathNotice :: MsgFunc_CfVoice( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	int action = reader.ReadByte();
	const bool bCT = ( strcmp( CfVoiceSuffix(), "GR" ) == 0 );
	const char *file = NULL;

	// 包里的文件名大小写并不统一（g/S、S/s），这里直接写死真实文件名
	switch (action)
	{
	case 1: file = bCT ? "Fireinthehole_Grenade_GR.wav" : "Fireinthehole_grenade_BL.wav"; break;
	case 2: file = bCT ? "Fireinthehole_Flashbang_GR.wav" : "Fireinthehole_Flashbang_BL.wav"; break;
	case 3: file = bCT ? "Fireinthehole_Smoke_GR.wav" : "Fireinthehole_smoke_BL.wav"; break;
	case 10: file = bCT ? "Round_End_Win_GR.wav" : "Round_End_Win_BL.wav"; break;
	case 11: file = bCT ? "Round_End_Lose_GR.wav" : "Round_End_Lose_BL.wav"; break;
	case 12: file = bCT ? "Round_End_Draw_GR.wav" : "Round_End_Draw_BL.wav"; break;
	default: return 1;
	}

	CfPlayVoiceFile(file);

	return 1;
}

// This message handler may be better off elsewhere
// C4 拆除完成：拆弹的保卫者本人底部中央弹 badge_c4defuse（不点亮连杀五角星）
int CHudDeathNotice :: MsgFunc_C4Defused( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	int defuser = reader.ReadByte();
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	if ( lp && defuser == lp->index && gHUD.m_androidhud && gHUD.m_androidhud->value != 0 )
	{
		m_bKillFlashNormal = false;
		AddKillBadge( KB_C4DEFUSE, 1.6f, false );
		if ( cl_kill_sound && cl_kill_sound->value != 0 )
		{
			const char *suffix = CfVoiceSuffix();
			CfPlayVoiceFile( strcmp(suffix, "GR") == 0 ? "Round_End_Defuse_GR.wav" : "Round_End_Defuse_BL.wav" );
		}
	}

	return 1;
}

// C4 安放完成：安放者本人底部中央弹 badge_c4（不点亮连杀五角星）
int CHudDeathNotice :: MsgFunc_C4Planted( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	int planter = reader.ReadByte();
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	// 安放成功音：全场统一播 cf/firstkill.wav（通用音，不分阵营、不分男女），
	// 和首杀同一个通道（CHAN_ITEM），所以和人物喊话不会互相打断
	if ( cl_kill_sound && cl_kill_sound->value != 0 )
		PlayKillSound( "firstkill.wav", 1.0f );

	// 新 HUD 下才走 CF 风格图标；旧 HUD 保持 CS1.6 原反馈
	if ( lp && planter == lp->index && gHUD.m_androidhud && gHUD.m_androidhud->value != 0 )
	{
		m_bKillFlashNormal = false;		// 安包不点亮五角星
		AddKillBadge( KB_C4, 1.6f, false );

		// 安放成功音 2：安放者本人的人物喊话（和上面的 firstkill 同时播，两路通道互不打断）
		// 按阵营分文件：保卫 Bomb_Plant_GR / 潜伏 Bomb_plant_BL_A_1
		// 按角色分男女目录：cf/female/MSG 有就用女声，没有回退 cf/male/MSG
		if ( cl_kill_sound && cl_kill_sound->value != 0 )
		{
			const char *suffix = CfVoiceSuffix();
			CfPlayVoiceFile( strcmp(suffix, "GR") == 0 ? "Bomb_Plant_GR.wav" : "Bomb_plant_BL_A_1.wav" );
		}
	}

	return 1;
}

int CHudDeathNotice :: MsgFunc_DeathMsg( const char *pszName, int iSize, void *pbuf )
{
	m_iFlags |= HUD_DRAW;

	BufferReader reader( pszName, pbuf, iSize );

	int killer = reader.ReadByte();
	int victim = reader.ReadByte();
	int headshot = reader.ReadByte();
	int multiKills = 0;
	int idx = gEngfuncs.GetLocalPlayer()->index;

	char killedwith[32];
	strncpy( killedwith, "d_", sizeof(killedwith) );
	strcat( killedwith, reader.ReadString() );

	// 服务端 DeathMsg 追加的穿墙击杀标记（1 = 这一发子弹穿透墙面/物体后命中）
	int wallshot = 0;
	if( !reader.Eof() )
		wallshot = reader.ReadByte();

	// 服务端追加的瞬间开镜（AWP 快狙）标记
	int quickscope = 0;
	if( !reader.Eof() )
		quickscope = reader.ReadByte();

	// 服务端追加的"未开镜命中"（盲狙）标记
	int noscope = 0;
	if( !reader.Eof() )
		noscope = reader.ReadByte();

	// 服务端追加的"空中命中"标记
	int jumpkill = 0;
	if( !reader.Eof() )
		jumpkill = reader.ReadByte();

	// 服务端追加的"烟中命中"标记
	int smokekill = 0;
	if( !reader.Eof() )
		smokekill = reader.ReadByte();

	// 服务端追加的"闪白后命中"标记
	int flashkill = 0;
	if( !reader.Eof() )
		flashkill = reader.ReadByte();

	// 一局只有一个首杀：本场（换图前）第一个产生击杀的人锁定为唯一首杀者。
	// 别人先杀 → 名额当场用掉，之后任何人都不再弹；自杀不占用名额、也不弹。
	if( killer > 0 && killer != victim && !m_bFirstBloodTaken )
	{
		m_bFirstBloodTaken = true;
		m_iFirstBloodKiller = killer;		// 锁定唯一首杀者
	}

	// 记录最近一次杀掉我的人，用于 Revenge（复仇）徽章判定
	if( victim == idx )
	{
		m_iLastKiller = killer;

		// 阵亡喊声：爆头/被一枪带走 → Die_HighDamage，其余 Die_LowDamage
		{
			char szVoice[64];
			const char *suffix = CfVoiceSuffix();

			if (headshot)
				snprintf(szVoice, sizeof(szVoice), "Die_HighDamage_%s.wav", suffix);
			else
				snprintf(szVoice, sizeof(szVoice), "Die_LowDamage_%s.wav", suffix);

			CfPlayVoiceFile(szVoice);
		}

		// 被击杀提示：击杀者头顶显示 killer 标记
		if( killer != idx && killer > 0 )
		{
			m_iKillerIdx = killer;
			m_flKillerShowTime = gHUD.m_flTime;
			m_bKillerShow = true;
			m_iFlags |= HUD_DRAW;
		}
	}

	//if (gViewPort)
	//	gViewPort->DeathMsg( killer, victim );
	gHUD.m_Scoreboard.DeathMsg( killer, victim );

	gHUD.m_Spectator.DeathMessage(victim);

	for (int j = 0; j < MAX_DEATHNOTICES; j++)
	{
		if (rgDeathNoticeList[j].iId == 0)
			break;

		if (rgDeathNoticeList[j].DrawBg == DB_KILL)
			multiKills++;
	}

	if (1/*cl_killmessage->value*/)
	{
		if (killer == idx && victim != idx)
		{
			m_killNums++;
			m_showIcon = false;

			// 连杀判断：4 秒窗口内连续击杀才算连杀，超时重置
			float flStreakWindow = (cl_killstreak_time && cl_killstreak_time->value > 0.1f) ? cl_killstreak_time->value : 4.0f;
			if (m_fLastKillTime > 0.0f && (gHUD.m_flTime - m_fLastKillTime) <= flStreakWindow)
				m_iStreak++;
			else
				m_iStreak = 1;
			m_fLastKillTime = gHUD.m_flTime;

			// 第一代连杀提示：2 杀起显示 death/2kill.tga，7 杀及以上用 7kill.tga
			if( m_iStreak >= 2 )
			{
				m_iStreakBadge = ( m_iStreak > 7 ) ? 7 : m_iStreak;
				m_flStreakBadgeStart = gHUD.m_flTime;
				LoadKillStreakTex();
			}


			// 新 HUD（android_hud）启用时：用 CF 击杀反馈，屏蔽 CS1.6 的 speak 语音与 KILL 大字
			const bool bNewHud = (gHUD.m_androidhud && gHUD.m_androidhud->value != 0);

			// CrossStrike 风格：按击杀类型入 killmark 队列（刀杀 / 连续爆头金 / 首爆 / 普通）
			int killmarkType = 1;
			if (!strcmp(killedwith, "d_knife"))
				killmarkType = 5;
			else if (headshot)
				killmarkType = m_bLastHeadshot ? 3 : 2;

			// CrossStrike 击杀徽章反馈（killmark/1）
			// 顶部横幅：首杀 / 复仇
			bool bFirstKill = ( !m_bFirstBloodShown && m_iFirstBloodKiller == idx && m_iKillCount == 0 );
			int multiLevel = m_iStreak;

			if (bFirstKill)
			{
				m_bFirstBloodShown = true;		// 整局只弹这一次
				AddKillBadge(KB_FIRSTKILL, 1.8f, true);
			}

			if (m_iLastKiller == victim)
				AddKillBadge(KB_REVENGE, 1.8f, true);

			// 底部中央 killmark：CF 风格一次只显示一枚
			// 规则：从双杀（streak >= 2）开始，不论爆头 / 刀杀 / 雷杀，统一走 badge_multi 连杀图标；
			//        streak == 1 时才按击杀方式挑专用徽章。
			// 连杀映射：2 杀 → badge_multi2、3 杀 → badge_multi3 … 6 杀 → badge_multi6，
			//            7 杀及以后再往上统一显示 badge_multi6
			int bottomBadge = KB_MULTI1;	// 普通击杀
			if (multiLevel >= 2)		// 进入连杀统一走 badge_multi2..6，穿墙也照此
			{
				int idx = multiLevel;
				if (idx > 6) idx = 6;			// 6 杀以上固定 badge_multi6
				bottomBadge = KB_MULTI1 + (idx - 1);
			}
			else if (wallshot)
			{
				// 穿墙击杀再按有没有爆头细分：
				//   穿墙 + 爆头 → 金色/普通穿墙爆头徽章
				//   穿墙 + 非爆头 → badge_wallshot
				if (headshot)
					bottomBadge = m_bLastHeadshot ? KB_HEADWALLSHOT_GOLD : KB_HEADWALLSHOT;
				else
					bottomBadge = KB_WALLSHOT;
			}
			else if (!strcmp(killedwith, "d_knife"))
				bottomBadge = KB_KNIFE;
			else if (!strcmp(killedwith, "d_grenade"))
				bottomBadge = KB_GRENADE;
			// badge_c4 只在「C4 安放完成」时显示，C4 炸死人不走这枚徽章
			else if (headshot)
				bottomBadge = m_bLastHeadshot ? KB_HEADSHOT_GOLD : KB_HEADSHOT;

			AddKillBadge(bottomBadge, 1.6f, false);

			// 规则修正：未进入连杀（streak == 1）时，爆头 / 刀杀 / 手雷 / C4 用各自专用图标且不点亮五角星；
			//           一旦进入连杀（streak >= 2）统一走 badge_multi2..6，并点亮五角星
			if( multiLevel >= 2 )
				m_bKillFlashNormal = true;
			else
				m_bKillFlashNormal = ( !headshot
					&& strcmp( killedwith, "d_knife" ) != 0
					&& strcmp( killedwith, "d_grenade" ) != 0
					&& strcmp( killedwith, "d_c4" ) != 0 );

			AddKillmark(killmarkType);
			m_bGoldHeadShot = ( headshot && m_bLastHeadshot );   // 连续爆头（金），要在覆盖 m_bLastHeadshot 前算
			m_bLastHeadshot = headshot ? true : false;

			// 击杀音效（两路同时响）：
			//   1) 每次击杀图标都播 cf/firstkill.wav（CHAN_ITEM）
			//   2) 人物喊话按击杀方式走 cf/male/MSG/（CHAN_AUTO，不会打断第一条）
			if (bNewHud && cl_kill_sound && cl_kill_sound->value != 0)
			{
				PlayKillSound("firstkill.wav", 1.0f);

				char szVoice[64] = "";
				const char *suffix = CfVoiceSuffix();

				// 手雷雷杀始终优先；进入连杀（streak >= 2）后统一喊连杀语音，
				// 爆头/刀杀在连杀阶段都不再单独喊自己的音效（和 CF 一致）
				if (strstr(killedwith, "grenade"))
					snprintf(szVoice, sizeof(szVoice), "Grenadekill_%s.wav", suffix);
				else if (multiLevel >= 2)
				{
					int lv = multiLevel;
					if (lv > 8) lv = 8;
					snprintf(szVoice, sizeof(szVoice), "MultiKill_%d_%s.wav", lv, suffix);
				}
				else if (strstr(killedwith, "knife"))
					snprintf(szVoice, sizeof(szVoice), "Knifekill_%s.wav", suffix);
				else if (headshot)
					snprintf(szVoice, sizeof(szVoice), "Headshot_%s.wav", suffix);

				// 全部满音量 1.0，和击杀图标同一个 tick 立刻喊，不做任何延迟
				if (szVoice[0])
					CfPlayVoiceFile(szVoice, 1.0f);
			}


			// 其余击杀音效暂未接入，新 HUD 下只保留图标反馈
			if (!bNewHud)
			{
				if (headshot)
				{
					if (!multiKills)
						gEngfuncs.pfnClientCmd("speak \"HeadShot\"\n");

					m_showIcon = true;
					m_iconIndex = 1;
					m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
				}

				if (!strcmp(killedwith, "d_grenade"))
				{
					if (!multiKills)
						gEngfuncs.pfnClientCmd("speak \"GotIt\"\n");

					m_showIcon = true;
					m_iconIndex = 3;
					m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
				}
			}
		}

		if (!strcmp(killedwith, "d_knife") && !g_PlayerExtraInfo[killer].zombie)
		{
			bool bNewHud = (gHUD.m_androidhud && gHUD.m_androidhud->value != 0);

			if (killer == idx && !bNewHud)
			{
				if(!multiKills)
					gEngfuncs.pfnClientCmd("speak \"Humililation\"\n");

				m_showIcon = true;
				m_iconIndex = 2;
				m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
			}

			if (victim == idx)
			{
				gEngfuncs.pfnClientCmd("speak \"OhNo\"\n");

				m_showIcon = true;
				m_iconIndex = 2;
				m_killIconTime = gHUD.m_flTime + KILLICON_DISPLAY_TIME;
			}
		}

		if (killer == idx && victim != idx)
		{
			// 新 HUD 下用 CF 连杀反馈，屏蔽 CS1.6 的 DoubleKill/TripleKill 语音与 KILL 大字
			bool bNewHud = (gHUD.m_androidhud && gHUD.m_androidhud->value != 0);
			if (!bNewHud)
			{
			switch (multiKills)
			{
			case 0:
			{
				m_showKill = true;
				m_multiKills = 1;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}

			case 1:
			{
				gEngfuncs.pfnClientCmd("speak \"DoubleKill\"\n");

				m_showKill = true;
				m_multiKills = 2;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}

			case 2:
			{
				gEngfuncs.pfnClientCmd("speak \"TripleKill\"\n");

				m_showKill = true;
				m_multiKills = 3;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}

			default:
			{
				gEngfuncs.pfnClientCmd("speak \"MultiKill\"\n");

				m_showKill = true;
				m_multiKills = 4;
				m_killEffectTime = gHUD.m_flTime + KILLEFFECT_DISPLAY_TIME;
				break;
			}
			}

			switch (m_killNums)
			{
			case 5:
			{
				gEngfuncs.pfnClientCmd("speak \"Excellent\"\n");
				break;
			}

			case 10:
			{
				gEngfuncs.pfnClientCmd("speak \"Incredible\"\n");
				break;
			}

			case 15:
			{
				gEngfuncs.pfnClientCmd("speak \"Crazy\"\n");
				break;
			}

			case 20:
			{
				gEngfuncs.pfnClientCmd("speak \"CantBelive\"\n");
				break;
			}

			case 25:
			{
				gEngfuncs.pfnClientCmd("speak \"OutofWorld\"\n");
				break;
			}
			}
			}	// if (!bNewHud)
		}
	}

	int i;
	for ( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if ( rgDeathNoticeList[i].iId == 0 )
			break;
	}
	if ( i == MAX_DEATHNOTICES )
	{ // move the rest of the list forward to make room for this item
		memmove( rgDeathNoticeList, rgDeathNoticeList+1, sizeof(DeathNoticeItem) * MAX_DEATHNOTICES );
		i = MAX_DEATHNOTICES - 1;
	}

	//if (gViewPort)
		//gViewPort->GetAllPlayersInfo();
	gHUD.m_Scoreboard.GetAllPlayersInfo();

	// Get the Killer's name
	const char *killer_name = g_PlayerInfoList[ killer ].name;
	if ( !killer_name )
	{
		killer_name = "";
		rgDeathNoticeList[i].szKiller[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].KillerColor = GetClientColor( killer );
		strncpy( rgDeathNoticeList[i].szKiller, killer_name, MAX_PLAYER_NAME_LENGTH );
		rgDeathNoticeList[i].szKiller[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Get the Victim's name
	const char *victim_name = NULL;
	// If victim is -1, the killer killed a specific, non-player object (like a sentrygun)
	if ( ((signed char)victim) != -1 )
		victim_name = g_PlayerInfoList[ victim ].name;
	if ( !victim_name )
	{
		victim_name = "";
		rgDeathNoticeList[i].szVictim[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].VictimColor = GetClientColor( victim );
		strncpy( rgDeathNoticeList[i].szVictim, victim_name, MAX_PLAYER_NAME_LENGTH );
		rgDeathNoticeList[i].szVictim[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Is it a non-player object kill?
	if ( ((signed char)victim) == -1 )
	{
		rgDeathNoticeList[i].bNonPlayerKill = true;

		// Store the object's name in the Victim slot (skip the d_ bit)
		strncpy( rgDeathNoticeList[i].szVictim, killedwith+2, sizeof(killedwith) );
	}
	else
	{
		if ( killer == victim || killer == 0 )
			rgDeathNoticeList[i].bSuicide = true;

		if ( !strncmp( killedwith, "d_teammate", sizeof(killedwith)  ) )
			rgDeathNoticeList[i].bTeamKill = true;
	}

	rgDeathNoticeList[i].iHeadShotId = headshot;
	rgDeathNoticeList[i].bGoldHead = ( headshot && m_bGoldHeadShot );
	rgDeathNoticeList[i].bNoScope = ( noscope != 0 );
	rgDeathNoticeList[i].bJumpKill = ( jumpkill != 0 );
	rgDeathNoticeList[i].bSmokeKill = ( smokekill != 0 );
	rgDeathNoticeList[i].bFlashKill = ( flashkill != 0 );

	// Find the sprite in the list
	int spr = gHUD.GetSpriteIndex( killedwith );

	rgDeathNoticeList[i].iId = spr;

	rgDeathNoticeList[i].flDisplayTime = gHUD.m_flTime + hud_deathnotice_time->value;


	if (victim == idx)
		rgDeathNoticeList[i].DrawBg = DB_DEATH;
	else if (killer == idx)
		rgDeathNoticeList[i].DrawBg = DB_KILL;
	else
		rgDeathNoticeList[i].DrawBg = DB_NONE;

	// 自己这条击杀通知带连杀徽章（和 CSO 一样贴在行首）
	rgDeathNoticeList[i].bWallshot = wallshot ? true : false;
	rgDeathNoticeList[i].bQuickScope = quickscope ? true : false;
	snprintf( rgDeathNoticeList[i].szWeapon, sizeof( rgDeathNoticeList[i].szWeapon ), "%s", killedwith );
	rgDeathNoticeList[i].iStreakLevel = 0;
	if( killer == idx && m_iStreak >= 2 )
		rgDeathNoticeList[i].iStreakLevel = ( m_iStreak > 7 ) ? 7 : m_iStreak;

	if (rgDeathNoticeList[i].bNonPlayerKill)
	{
		ConsolePrint( rgDeathNoticeList[i].szKiller );
		ConsolePrint( " killed a " );
		ConsolePrint( rgDeathNoticeList[i].szVictim );
		ConsolePrint( "\n" );
	}
	else
	{
		// record the death notice in the console
		if ( rgDeathNoticeList[i].bSuicide )
		{
			ConsolePrint( rgDeathNoticeList[i].szVictim );

			if ( !strncmp( killedwith, "d_world", sizeof(killedwith)  ) )
			{
				ConsolePrint( " died" );
			}
			else
			{
				ConsolePrint( " killed self" );
			}
		}
		else if ( rgDeathNoticeList[i].bTeamKill )
		{
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed his teammate " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
		}
		else
		{
			if( headshot )
				ConsolePrint( "*** ");
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
		}

		if ( *killedwith && (*killedwith > 13 ) && strncmp( killedwith, "d_world", sizeof(killedwith) ) && !rgDeathNoticeList[i].bTeamKill )
		{
			if ( headshot )
				ConsolePrint(" with a headshot from ");
			else
				ConsolePrint(" with ");

			ConsolePrint( killedwith+2 ); // skip over the "d_" part
		}

		if( headshot ) ConsolePrint( " ***");
		ConsolePrint( "\n" );
	}

	return 1;
}




