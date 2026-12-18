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
// battery.cpp
//
// implementation of CHudBattery class
//

#include "stdio.h"
#include "hud.h"
#include "parsemsg.h"
#include "cl_util.h"
#include "draw_util.h"
#include "healthavatar.h"
#include "triangleapi.h"

DECLARE_MESSAGE( m_Battery, Battery )
DECLARE_MESSAGE( m_Battery, ArmorType )

// ACE 面板纹理（gfx/vgui，资源包 zip 内提供）
static UniqueTexture s_texAceMain;	// 第一名 ACE 主面板（ACE_MAIN.tga）
static UniqueTexture s_texAceMinor;	// 第二名 ACE 副面板（ACE_MINOR.tga）
static int s_aceRank = 0;		// 上次排名：0=无，1=第一，2=第二

int CHudBattery::Init( void )
{
	m_iBat = 0;
	m_fFade = 0;
	m_iFlags = 0;
	m_enArmorType = Vest;

	HOOK_MESSAGE( Battery );
	HOOK_MESSAGE( ArmorType );
	gHUD.AddHudElem( this );

	return 1;
}

int CHudBattery::VidInit( void )
{
	m_hEmpty[Vest].SetSpriteByName("suit_empty");
	m_hFull[Vest].SetSpriteByName("suit_full");
	m_hEmpty[VestHelm].SetSpriteByName("suithelmet_empty");
	m_hFull[VestHelm].SetSpriteByName("suithelmet_full");
	R_InitTexture(m_pTexture_Black, "resource/hud/csgo/blackright");
	R_InitTexture(m_texArmorBg, "gfx/vgui/armor_bg");	// 安卓版护甲横条
	R_InitTexture(s_texAceMain, "gfx/vgui/ACE_MAIN");	// ACE 主面板（第一名）
	R_InitTexture(s_texAceMinor, "gfx/vgui/ACE_MINOR");	// ACE 副面板（第二名）
	m_iHeight = m_hFull[Vest].rect.bottom - m_hEmpty[Vest].rect.top;
	m_fFade = 0;

	return 1;
}

void CHudBattery::InitHUDData( void )
{
	m_enArmorType = Vest;
}

int CHudBattery:: MsgFunc_Battery(const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	m_iFlags |= HUD_DRAW;
	int x = reader.ReadShort();

	if( x != m_iBat )
	{
		m_fFade = FADE_TIME;
		m_iBat = x;
	}

	return 1;
}

int CHudBattery::DrawBar(int x, int y, int width, int height, float f, int& r, int& g, int& b, int& a)
{

	f = bound(0, f, 1);
	int w = f * width;
	if (f)
	{
		if (w <= 0)
			w = 1;
		FillRGBA(x, y, w, height, r, g, b, a);
		x += w;
		width -= w;
	}

	return (x + width);
}

int CHudBattery::Draw( float flTime )
{
	if( gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH )
		return 1;

	if (!(gHUD.m_iWeaponBits & (1<<(WEAPON_SUIT)) ))
		return 1;

	int r, g, b, x, y, a, x1;
	int ArmorWidth, ArmorHeight;
	wrect_t rc;

	rc = m_hEmpty[m_enArmorType].rect;

	// battery can go from 0 to 100 so * 0.01 goes from 0 to 1
	rc.top += m_iHeight * ((float)( 100 - ( min( 100, m_iBat ))) * 0.01f );

	DrawUtils::UnpackRGB( r, g, b, gHUD.m_csgohud->value? RGB_WHITE : RGB_YELLOWISH );
	if (gHUD.m_csgohud->value)
		a = 255;
	// Has health changed? Flash the health #
	if( m_fFade )
	{
		if( m_fFade > FADE_TIME )
			m_fFade = FADE_TIME;

		m_fFade -= (gHUD.m_flTimeDelta * 20);

		if( m_fFade <= 0 )
		{
			a = 128;
			m_fFade = 0;
		}

		// Fade the health number back to dim
		if (!gHUD.m_csgohud->value)
			a = MIN_ALPHA +  (m_fFade / FADE_TIME) * 128;

	}
	else
	{
		if (!gHUD.m_csgohud->value)
			a = MIN_ALPHA;
	}

	DrawUtils::ScaleColors( r, g, b, a );

	ArmorWidth = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;
	ArmorHeight = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).bottom - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).top;
	y = ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2;
	x = ScreenWidth / 5;

	if (gHUD.m_csgohud->value)
	{
		gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
		gEngfuncs.pTriAPI->Color4ub(0, 0, 0, 100);
		if (m_pTexture_Black) m_pTexture_Black->Bind();
		DrawUtils::Draw2DQuadScaled(x - ArmorWidth, y - gHUD.m_iFontHeight / 2, x - ArmorWidth + ScreenWidth / 5 - ArmorWidth, ScreenHeight);
	}

	if (gHUD.m_androidhud->value)
	{
		// 安卓版：gfx/vgui/armor_bg 护甲横条(含AC字样)在左下，HP 横条上方一行
		const int abw = 160, abh = 30;
		x = CfHudPanelX();
		y = ScreenHeight - 30 - 12 - abh - 6;

		gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
		gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
		if (m_texArmorBg) { m_texArmorBg->Bind(); DrawUtils::Draw2DQuadScaled(x, y, x + abw, y + abh); }
		else { FillRGBA(x, y, abw, abh, 0, 0, 0, 160); FillRGBA(x, y, abw, 2, 160, 160, 160, 180); FillRGBA(x, y + abh - 2, abw, 2, 160, 160, 160, 180); }	// 纹理未加载兜底
		// AC 数字：垂直居中后再下移 10% 面板高（与 HP 保持一致）
		float nsF = ( gHUD.m_androidhud && gHUD.m_androidhud->value && gHUD.m_numScale && gHUD.m_numScale->value > 0.1f ) ? gHUD.m_numScale->value : 1.0f;
		int dh = (int)( ArmorHeight * nsF * 0.80f );
		DrawUtils::DrawHudNumberScaled(x + abw / 2 - (ArmorWidth * 3 - ArmorWidth / 2), y + (abh - dh) / 2 + (int)( abh * 0.10f ), DHN_3DIGITS | DHN_DRAWZERO, m_iBat, 255, 255, 255, 0.80f);
		// ACE 面板：kills 排名第一/第二时显示（主/副），掉到第二触发灰色音效
		{
			int myIdx = 0, myFrags = 0;
			if (gEngfuncs.GetLocalPlayer())
			{
				myIdx = gEngfuncs.GetLocalPlayer()->index;
				if (myIdx > 0 && myIdx <= MAX_PLAYERS)
					myFrags = g_PlayerExtraInfo[myIdx].frags;
			}
			int higher = 0;	// 比本机 kills 高的玩家数
			int bestFrags = -1, bestCount = 0;
			for (int pi = 1; pi <= MAX_PLAYERS; pi++)
			{
				int f = g_PlayerExtraInfo[pi].frags;
				if (f > bestFrags) { bestFrags = f; bestCount = 1; }
				else if (f == bestFrags) bestCount++;
				if (f > myFrags) higher++;
			}
			int rank = 0;	// 1=唯一第一（主ACE），2=第二（副ACE）
			if (myIdx > 0)
			{
				if (higher == 0 && bestCount == 1 && myFrags >= 1) rank = 1;
				else if (higher == 1) rank = 2;
			}

			// 状态变化音效：进入第一名播 ACE 音效；进入第二名（含直接升到第二、或从第一掉下）播灰色音效
			// ACE 音效走 pfnPlaySoundByNameAtPitch（引擎侧 CHAN_AUTO），
			// 与击杀 firstkill.wav（pfnPlaySoundByName / CHAN_ITEM）分通道，可同时播放
			if (rank == 1 && s_aceRank != 1)
			{
				char szAceSnd[] = "cf/UI_Ace_Inform.wav";
				gEngfuncs.pfnPlaySoundByNameAtPitch(szAceSnd, 1.0f, 100);
			}
			else if (rank == 2 && s_aceRank != 2)
			{
				char szAceSnd[] = "cf/UI_Ace_Inform_Gray.wav";
				gEngfuncs.pfnPlaySoundByNameAtPitch(szAceSnd, 1.0f, 100);
			}
			s_aceRank = rank;

			if (rank == 1 || rank == 2)
			{
				const int aceW = 130, aceH = 40;
				int ax = x;			// 左边缘与 AC 横条对齐
				int ay = y - aceH - 4;		// AC 面板正上方
				UniqueTexture &tex = (rank == 1) ? s_texAceMain : s_texAceMinor;
				if (tex)
				{
					gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
					gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
					tex->Bind();
					DrawUtils::Draw2DQuadScaled(ax, ay, ax + aceW, ay + aceH);
				}
			}
		}
		return 1;
	}

	// make sure we have the right sprite handles
	
	
	SPR_Set( m_hFull[m_enArmorType].spr, r, g, b );
	SPR_DrawAdditive( 0, x, y, &m_hFull[m_enArmorType].rect );

	if( rc.bottom > rc.top )
	{
		SPR_Set( m_hEmpty[m_enArmorType].spr, r, g, b );
		SPR_DrawAdditive( 0, x, y + (rc.top - m_hEmpty[m_enArmorType].rect.top), &rc );
	}



	x += (m_hEmpty[m_enArmorType].rect.right - m_hEmpty[m_enArmorType].rect.left);
	float ns = gHUD.m_csgohud->value ? 0.80f : 1.0f;	// cs1.6: spr 原生大小；csgo: 0.8
	x = DrawUtils::DrawHudNumberScaled( x, y, DHN_3DIGITS|DHN_DRAWZERO, m_iBat, r, g, b , ns);
	if (gHUD.m_csgohud->value)
	{
		
		float f = (float)m_iBat / (float)100;
		x = DrawBar(x + ArmorWidth / 2, y + 2.5, ArmorWidth * 5, ArmorHeight * 0.8, f, r, g, b, a);
	}

	return 1;
}

int CHudBattery::MsgFunc_ArmorType(const char *pszName,  int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	m_enArmorType = (armortype_t)reader.ReadByte();

	return 1;
}
