/*
zbs.cpp - CSMoE Client HUD : Radar
Copyright (C) 2019 Moemod Yanase

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "draw_util.h"
#include "triangleapi.h"

#include "hud_sub_impl.h"
#include "gamemode/mods_const.h"

#include "legacy/hud_radar_legacy.h"
#include "modern/hud_radar_modern.h"


DECLARE_COMMAND( m_Radar, ShowRadar )
DECLARE_COMMAND( m_Radar, HideRadar )
DECLARE_MESSAGE( m_Radar, Radar )
DECLARE_MESSAGE( m_Radar, HostageK )
DECLARE_MESSAGE( m_Radar, HostagePos )
DECLARE_MESSAGE( m_Radar, BombDrop )
DECLARE_MESSAGE( m_Radar, BombPickup )
DECLARE_MESSAGE( m_Radar, Location )
DECLARE_MESSAGE( m_Radar, BombSites )

char g_szLocation[2048];

struct CHudRadar::impl_t : THudSubDispatcher<CHudRadarLegacy, CHudRadarModern> {};

CHudRadar::CHudRadar() = default;
CHudRadar::~CHudRadar() = default;

int CHudRadar::Init()
{
	pimpl.reset(new impl_t());

	HOOK_MESSAGE( Radar );
	HOOK_COMMAND( "drawradar", ShowRadar );
	HOOK_COMMAND( "hideradar", HideRadar );
	HOOK_MESSAGE( HostageK );
	HOOK_MESSAGE( HostagePos );
	HOOK_MESSAGE( BombDrop );
	HOOK_MESSAGE( BombPickup );
	HOOK_MESSAGE( Location );
	HOOK_MESSAGE( BombSites );

	m_iFlags = HUD_DRAW;

	memset(g_szLocation, 0, sizeof(g_szLocation));

	gHUD.AddHudElem( this );
	return 1;
}

void CHudRadar::Reset()
{
	// 换图后清空旧站点坐标（等新地图的 BombSites 消息重新下发）
	gHUD.m_iBombSiteCount = 0;
	memset( gHUD.m_szBombSiteName, 0, sizeof( gHUD.m_szBombSiteName ) );

	// make radar don't draw old players after new map
	for( int i = 0; i < 34; i++ )
	{
		g_PlayerExtraInfo[i].radarflashes = 0;

		if (i <= MAX_HOSTAGES)
		{
			g_HostageInfo[i].radarflashes = 0;
			g_HostageInfo[i].dead = true;
		}
	}
	pimpl->for_each(&IBaseHudSub::Reset);
}

void CHudRadar::InitHUDData(void)
{
	pimpl->for_each(&IBaseHudSub::InitHUDData);
}


void CHudRadar::Shutdown( void )
{
	pimpl = nullptr;
}

int CHudRadar::VidInit(void)
{
	pimpl->for_each(&IBaseHudSub::VidInit);
	return 1;
}

int CHudRadar::Draw(float time)
{
	//pimpl->for_each(&IBaseHudSub::Draw, time);
	auto& modern = pimpl->get<CHudRadarModern>();
	auto& legacy = pimpl->get<CHudRadarLegacy>();
	// 原来的写法排除了 MOD_NONE，而经典爆破（bomb defuse）在 CSMoE 里正是 gamemode "none"，
	// 所以爆破图一直走 legacy 雷达、新面板出不来。现在只排除单人/多人兼容档。
	// CF 圆盘新雷达：恢复成始终启用（不再受 android_hud 开关影响）
	// CF 圆盘雷达在所有模式统一加载：不再按 gamemode 分支，
	// 也不要求存在 overview 地图 txt —— 没有地图就用面板 + 中心箭头照样显示。
	if (modern.PanelReady())
	{
		modern.Draw(time);
		gHUD.m_bMordenRadar = TRUE;
	}
	else
	{
		legacy.Draw(time);
		gHUD.m_bMordenRadar = FALSE;
	}

	return 1;
}

void CHudRadar::Think(void)
{
	pimpl->for_each(&IBaseHudSub::Think);
}

void CHudRadar::UserCmd_HideRadar()
{
	m_iFlags &= ~HUD_DRAW;
}

void CHudRadar::UserCmd_ShowRadar()
{
	m_iFlags |= HUD_DRAW;
}

int CHudRadar::MsgFunc_Radar(const char *pszName,  int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	int index = reader.ReadByte();
	g_PlayerExtraInfo[index].origin.x = reader.ReadCoord();
	g_PlayerExtraInfo[index].origin.y = reader.ReadCoord();
	g_PlayerExtraInfo[index].origin.z = reader.ReadCoord();
	return 1;
}

// 服务端下发的 A/B 下包点坐标（世界坐标），供现代雷达画 siteA/siteB
int CHudRadar::MsgFunc_BombSites(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader( pszName, pbuf, iSize );

	int count = reader.ReadByte();
	if( count < 0 || count > CHud::MAX_BOMB_SITES )
		count = CHud::MAX_BOMB_SITES;

	gHUD.m_iBombSiteCount = count;

	for( int i = 0; i < count; i++ )
	{
		gHUD.m_BombSiteOrigin[i][0] = reader.ReadCoord();
		gHUD.m_BombSiteOrigin[i][1] = reader.ReadCoord();
		gHUD.m_BombSiteOrigin[i][2] = reader.ReadCoord();

		const char *szName = reader.ReadString();
		memset( gHUD.m_szBombSiteName[i], 0, sizeof( gHUD.m_szBombSiteName[i] ) );
		if( szName && szName[0] )
			strncpy( gHUD.m_szBombSiteName[i], szName, 3 );
		else
			gHUD.m_szBombSiteName[i][0] = (char)( 'A' + i );
	}

	return 1;
}

int CHudRadar::MsgFunc_BombDrop(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader( pszName, pbuf, iSize );

	g_PlayerExtraInfo[33].origin.x = reader.ReadCoord();
	g_PlayerExtraInfo[33].origin.y = reader.ReadCoord();
	g_PlayerExtraInfo[33].origin.z = reader.ReadCoord();

	g_PlayerExtraInfo[33].radarflashes = 99999;
	g_PlayerExtraInfo[33].radarflashtime = gHUD.m_flTime;
	g_PlayerExtraInfo[33].radarflashtimedelta = 0.5f;
	strncpy(g_PlayerExtraInfo[33].teamname, "TERRORIST", MAX_TEAM_NAME);
	g_PlayerExtraInfo[33].dead = false;
	g_PlayerExtraInfo[33].nextflash = true;

	int Flag = reader.ReadByte();
	g_PlayerExtraInfo[33].playerclass = Flag;

	if( Flag ) // bomb planted
	{
		gHUD.m_SpectatorGui.m_bBombPlanted = 0;
		// 新 HUD：顶部阵营比分下方要保留回合倒计时，安包后不能清掉 timer
		if( !( gHUD.m_androidhud && gHUD.m_androidhud->value != 0 ) )
			gHUD.m_Timer.m_iFlags = 0;
	}
	return 1;
}

int CHudRadar::MsgFunc_BombPickup(const char *pszName, int iSize, void *pbuf)
{
	g_PlayerExtraInfo[33].radarflashes = false;
	g_PlayerExtraInfo[33].dead = true;

	return 1;
}

int CHudRadar::MsgFunc_HostagePos(const char *pszName, int iSize, void *pbuf)
{

	BufferReader reader( pszName, pbuf, iSize );
	int Flag = reader.ReadByte();
	int idx = reader.ReadByte();
	if( idx <= MAX_HOSTAGES )
	{
		g_HostageInfo[idx].origin.x = reader.ReadCoord();
		g_HostageInfo[idx].origin.y = reader.ReadCoord();
		g_HostageInfo[idx].origin.z = reader.ReadCoord();
		g_HostageInfo[idx].dead = false;

		if( Flag == 1 ) // first message about this hostage, start flashing
		{
			g_HostageInfo[idx].radarflashes = 99999;
			g_HostageInfo[idx].radarflashtime = gHUD.m_flTime;
			g_HostageInfo[idx].radarflashtimedelta = 0.5f;
		}
	}

	return 1;
}

int CHudRadar::MsgFunc_HostageK(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader( pszName, pbuf, iSize );
	int idx = reader.ReadByte();
	if ( idx <= MAX_HOSTAGES )
	{
		g_HostageInfo[idx].dead = true;
		g_HostageInfo[idx].radarflashtime = gHUD.m_flTime;
		g_HostageInfo[idx].radarflashes = 15;
		g_HostageInfo[idx].radarflashtimedelta = 0.1f;
	}

	return 1;
}

int CHudRadar::MsgFunc_Location(const char * pszName, int iSize, void * pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	int iPlayerID = reader.ReadByte();
	if (iPlayerID == gEngfuncs.GetLocalPlayer()->index)
		strcpy(g_szLocation, reader.ReadString());

	return 1;
}

int CHudRadar::GetRadarSize() const
{
	if (ScreenWidth >= 640)
		return 128;
	else
		return 64;
}