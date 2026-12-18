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
// Health.cpp
//
// implementation of CHudHealth class
//

#include "stdio.h"
#include "stdlib.h"
#include "math.h"

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include <string.h>
#include "eventscripts.h"

#include "draw_util.h"
#include "const/const_client.h"
#include "triangleapi.h"
#include "gamemode/mods_const.h"	// MOD_ZB1：新 HUD 判断用
#include "healthavatar.h"	// CF 安卓版左下角角色头像


DECLARE_MESSAGE(m_Health, Health )
DECLARE_MESSAGE(m_Health, Damage )
DECLARE_MESSAGE(m_Health, ScoreAttrib )
DECLARE_MESSAGE(m_Health, ClCorpse )

constexpr auto PAIN_NAME = "sprites/%d_pain.spr";
constexpr auto DAMAGE_NAME = "sprites/%d_dmg.spr";
constexpr auto EPSILON = 0.4f;

int giDmgHeight, giDmgWidth;

float g_LocationColor[3];

int giDmgFlags[NUM_DMG_TYPES] = 
{
	DMG_POISON,
	DMG_ACID,
	DMG_FREEZE|DMG_SLOWFREEZE,
	DMG_DROWN,
	DMG_BURN|DMG_SLOWBURN,
	DMG_NERVEGAS,
	DMG_RADIATION,
	DMG_SHOCK,
	DMG_CALTROP,
	DMG_TRANQ,
	DMG_CONCUSS,
	DMG_HALLUC
};

enum
{
	ATK_FRONT = 0,
	ATK_RIGHT,
	ATK_REAR,
	ATK_LEFT
};

int CHudHealth::Init(void)
{
	HOOK_MESSAGE(Health);
	HOOK_MESSAGE(Damage);
	HOOK_MESSAGE(ScoreAttrib);
	HOOK_MESSAGE(ClCorpse);

	m_iHealth = 100;
	m_fFade = 0;
	m_iFlags = 0;
	m_bitsDamage = 0;
	giDmgHeight = 0;
	giDmgWidth = 0;

	for( int i = 0; i < 4; i++ )
		m_fAttack[i] = 0;

	memset(m_dmg, 0, sizeof(DAMAGE_IMAGE) * NUM_DMG_TYPES);

	CVAR_CREATE("cl_corpsestay", "600", FCVAR_ARCHIVE);

	// 新 HUD 受击提示（damage_indicator.tga，绕准心旋转）
	cl_pain_track      = CVAR_CREATE( "cl_pain_track", "1", FCVAR_ARCHIVE );		// 1 = 指北针追踪
	cl_pain_track_time = CVAR_CREATE( "cl_pain_track_time", "2.0", FCVAR_ARCHIVE );	// 追踪秒数
	cl_pain_size       = CVAR_CREATE( "cl_pain_size", "0.50", FCVAR_ARCHIVE );		// 图宽（短边比例）
	cl_pain_radius     = CVAR_CREATE( "cl_pain_radius", "0.0", FCVAR_ARCHIVE );		// 中心偏移（短边比例）
	cl_pain_y          = CVAR_CREATE( "cl_pain_y", "0.0", FCVAR_ARCHIVE );			// 垂直微调（屏高比例）
	m_vecDamageFrom = Vector( 0, 0, 0 );
	m_flDamageTime = -100.0f;


	// 新 HUD 独立受击提示（沿用原版 pain spr，位置可单独微调，不影响老 HUD）
	gHUD.AddHudElem(this);
	return 1;
}

void CHudHealth::Reset( void )
{
	// make sure the pain compass is cleared when the player respawns
	for( int i = 0; i < 4; i++ )
		m_fAttack[i] = 0;


	// 复活/换图：受击方向源与计时一起清掉，避免上一命（甚至上一张图）的方位被继续追绘
	m_vecDamageFrom = Vector( 0, 0, 0 );
	m_flDamageTime = -100.0f;

	// force all the flashing damage icons to expire
	m_bitsDamage = 0;
	for ( size_t i = 0; i < NUM_DMG_TYPES; i++ )
	{
		m_dmg[i].fExpire = 0;
	}
}

int CHudHealth::VidInit(void)
{
	m_hSprite = LoadSprite(PAIN_NAME);

	m_vAttackPos[ATK_FRONT].x = ScreenWidth  / 2 - SPR_Width ( m_hSprite, 0 ) / 2;
	m_vAttackPos[ATK_FRONT].y = ScreenHeight / 2 - SPR_Height( m_hSprite, 0 ) * 3;

	m_vAttackPos[ATK_RIGHT].x = ScreenWidth  / 2 + SPR_Width ( m_hSprite, 1 ) * 2;
	m_vAttackPos[ATK_RIGHT].y = ScreenHeight / 2 - SPR_Height( m_hSprite, 1 ) / 2;

	m_vAttackPos[ATK_REAR ].x = ScreenWidth  / 2 - SPR_Width ( m_hSprite, 2 ) / 2;
	m_vAttackPos[ATK_REAR ].y = ScreenHeight / 2 + SPR_Height( m_hSprite, 2 ) * 2;

	m_vAttackPos[ATK_LEFT ].x = ScreenWidth  / 2 - SPR_Width ( m_hSprite, 3 ) * 3;
	m_vAttackPos[ATK_LEFT ].y = ScreenHeight / 2 - SPR_Height( m_hSprite, 3 ) / 2;


	m_HUD_dmg_bio = gHUD.GetSpriteIndex( "dmg_bio" ) + 1;
	m_HUD_cross = gHUD.GetSpriteIndex( "cross" );
	// 新 HUD 受击提示单图：227×227，弧在上方，运行时绕屏幕中心旋转
	R_InitTexture( m_texPainIndicator, "gfx/vgui/damage_indicator" );
	if( !m_texPainIndicator )
		gEngfuncs.Con_Printf( "damage_indicator.tga not found: put it in csmoe/gfx/vgui/damage_indicator.tga\n" );
	R_InitTexture(m_pTexture_Black, "resource/hud/csgo/blackleft");
	// 安卓版 gfx/vgui/indicator 血量分段竖条
	R_InitTexture(m_texHealthBg, "gfx/vgui/indicator/health_bg");
	R_InitTexture(m_texHealthPanel, "gfx/vgui/health_bg");	// HP 横条（含 HP 字样）
	for (int i = 0; i < 10; i++)
	{
		char szName[48];
		snprintf(szName, sizeof(szName), "gfx/vgui/indicator/health_%d", i + 1);
		R_InitTexture(m_texHealthSeg[i], szName);
	}
	giDmgHeight = gHUD.GetSpriteRect(m_HUD_dmg_bio).right - gHUD.GetSpriteRect(m_HUD_dmg_bio).left;
	giDmgWidth = gHUD.GetSpriteRect(m_HUD_dmg_bio).bottom - gHUD.GetSpriteRect(m_HUD_dmg_bio).top;

	return 1;
}

int CHudHealth:: MsgFunc_Health(const char *pszName,  int iSize, void *pbuf )
{
	// TODO: update local health data
	BufferReader reader( pszName, pbuf, iSize );
	//int x = reader.ReadByte();
	int x = m_iHealth;
	
	if (iSize == 4)
	{
		x = reader.ReadShort();
		m_iMaxHealth = reader.ReadShort();
	}
	else
	{
		x = reader.ReadByte();
	}

	m_iFlags |= HUD_DRAW;
	
	// Only update the fade if we've changed health
	if (x != m_iHealth)
	{
		m_fFade = FADE_TIME;
		m_iHealth = x;
	}

	return 1;
}


int CHudHealth:: MsgFunc_Damage(const char *pszName,  int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	int armor = reader.ReadByte();	// armor
	int damageTaken = reader.ReadByte();	// health
	long bitsDamage = reader.ReadLong(); // damage bits

	vec3_t vecFrom;

	for ( int i = 0 ; i < 3 ; i++)
		vecFrom[i] = reader.ReadCoord();

	UpdateTiles(gHUD.m_flTime, bitsDamage);

	// Actually took damage?
	if ( damageTaken > 0 || armor > 0 )
	{
		CalcDamageDirection(vecFrom);
		if( g_iXash )
		{
			float time = damageTaken * 4.0f + armor * 2.0f;

			if( time > 200.0f ) time = 200.0f;
			if(gMobileAPI.pfnVibrate)
				gMobileAPI.pfnVibrate( time, 1 );
		}
	}
	return 1;
}

int CHudHealth:: MsgFunc_ScoreAttrib(const char *pszName,  int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	int index = reader.ReadByte();
	unsigned char flags = reader.ReadByte();
	g_PlayerExtraInfo[index].dead   = !!(flags & PLAYER_DEAD);
	g_PlayerExtraInfo[index].has_c4 = !!(flags & PLAYER_HAS_C4);
	g_PlayerExtraInfo[index].vip    = !!(flags & PLAYER_VIP);
	g_PlayerExtraInfo[index].zombie = !!(flags & PLAYER_ZOMBIE);
	return 1;
}
// Returns back a color from the
// Green <-> Yellow <-> Red ramp
void CHudHealth::GetPainColor(int& r, int& g, int& b, int& a)
{
#if 0
	int iHealth = m_iHealth;

	if (iHealth > 25)
		iHealth -= 25;
	else if (iHealth < 0)
		iHealth = 0;
	g = iHealth * 255 / 100;
	r = 255 - g;
	b = 0;
#else
	if (m_iHealth > 25)
	{
		DrawUtils::UnpackRGB(r, g, b, gHUD.m_csgohud->value ? RGB_WHITE : RGB_YELLOWISH);
	}
	else
	{
		r = 250;
		g = 0;
		b = 0;
	}
	if (gHUD.m_csgohud->value)
		a = 255;
	if (m_iHealth <= 15 && !gHUD.m_csgohud->value)
	{
		a = 255; // If health is getting low, make it bright red
	}
	else if (m_iHealth <= 25 && gHUD.m_csgohud->value)
	{
		a = 255;
	}
	else
	{
		// Has health changed? Flash the health #
		if (m_fFade)
		{
			m_fFade -= (gHUD.m_flTimeDelta * 20);

			if (m_fFade <= 0)
			{
				m_fFade = 0;
				if (!gHUD.m_csgohud->value)
					a = MIN_ALPHA;
			}
			else
			{
				if (gHUD.m_csgohud->value)
				{
					r = 255;
					g = 255 - (m_fFade / FADE_TIME) * 255;
					b = 255 - (m_fFade / FADE_TIME) * 255;
				}
				else
					a = MIN_ALPHA +  (m_fFade/FADE_TIME) * 128; // Fade the health number back to dim
			}
		}
		else
		{
			if (!gHUD.m_csgohud->value)
				a = MIN_ALPHA;
		}
	}

	
#endif 
}


int CHudHealth::Draw(float flTime)
{
	if( !(gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH ) && !gEngfuncs.IsSpectateOnly() )
	{
		DrawHealthBar( flTime );
		DrawDamage( flTime );
		DrawPain( flTime );
	}

	return 1;
}

void CHudHealth::DrawHealthBar( float flTime )
{
	int r, g, b;
	int a = 0, x, y, x1;
	int HealthWidth;
	int HealthHeight;

	GetPainColor( r, g, b, a );
	DrawUtils::ScaleColors(r, g, b, a );

	// Only draw health if we have the suit.
	if (gHUD.m_iWeaponBits & (1<<(WEAPON_SUIT)))
	{
		HealthHeight = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).bottom - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).top;
		HealthWidth = gHUD.GetSpriteRect(gHUD.m_HUD_number_0).right - gHUD.GetSpriteRect(gHUD.m_HUD_number_0).left;
		int CrossWidth = gHUD.GetSpriteRect(m_HUD_cross).right - gHUD.GetSpriteRect(m_HUD_cross).left;

		y = ScreenHeight - gHUD.m_iFontHeight - gHUD.m_iFontHeight / 2;
		x = CrossWidth / 2;

		if (gHUD.m_csgohud->value)
		{
			gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
			if(m_iHealth <= 25)
				gEngfuncs.pTriAPI->Color4ub(250, 0, 0, 70);
			else
				gEngfuncs.pTriAPI->Color4ub(0, 0, 0, 100);
			if (m_pTexture_Black) m_pTexture_Black->Bind();
			DrawUtils::Draw2DQuadScaled(0, y - gHUD.m_iFontHeight / 2, ScreenWidth / 5 - HealthWidth, ScreenHeight);
		}

		if (gHUD.m_androidhud->value)
		{
			// 安卓版左下角角色头像（阵营/性别选图 + 血量剪影 + 线稿叠加）
			HudDrawCfAvatar( m_iHealth, m_iMaxHealth );

			// 安卓版：indicator 血量竖条位于准心左侧（狙击开镜隐藏；背包面板开着也让位）；HP 横条(含HP字样)在左下
			if (!HUD_BagIsOpen() && !(gHUD.m_iFOV > 0 && gHUD.m_iFOV < 90))
			{
				const int bw = 26, bh = 78;
				int seg = (m_iHealth + 9) / 10;
				if (seg < 1) seg = 1;
				if (seg > 10) seg = 10;
				gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
				gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
				// 准心左侧竖条
				x = ScreenWidth / 2 - bw - 72;
				y = ScreenHeight / 2 - bh / 2;
				if (m_texHealthBg) { m_texHealthBg->Bind(); DrawUtils::Draw2DQuadScaled(x, y, x + bw, y + bh); }
				else { FillRGBA(x - 2, y - 2, bw + 4, bh + 4, 0, 0, 0, 140); FillRGBA(x, y, bw, bh, 255, 255, 255, 20); }	// bg 未加载兜底外框
				if (m_texHealthSeg[seg - 1]) { m_texHealthSeg[seg - 1]->Bind(); DrawUtils::Draw2DQuadScaled(x, y, x + bw, y + bh); }
			}
			// 左下 HP 横条（含 HP 字样）+ 数字
			const int hbw = 160, hbh = 30;
			x = CfHudPanelX();
			y = ScreenHeight - hbh - 12;
			if (m_texHealthPanel) { m_texHealthPanel->Bind(); DrawUtils::Draw2DQuadScaled(x, y, x + hbw, y + hbh); }
			else { FillRGBA(x, y, hbw, hbh, 0, 0, 0, 160); FillRGBA(x, y, hbw, 2, 160, 160, 160, 180); FillRGBA(x, y + hbh - 2, hbw, 2, 160, 160, 160, 180); }	// 面板未加载兜底
			// HP 数字：垂直居中后再下移 10% 面板高（与 HP 字样基线对齐）
			float nsF = ( gHUD.m_androidhud && gHUD.m_androidhud->value && gHUD.m_numScale && gHUD.m_numScale->value > 0.1f ) ? gHUD.m_numScale->value : 1.0f;
			int dh = (int)( HealthHeight * nsF * 0.80f );
			DrawUtils::DrawHudNumberScaled(x + hbw / 2 - (HealthWidth * 3 - HealthWidth / 2), y + (hbh - dh) / 2 + (int)( hbh * 0.10f ), DHN_3DIGITS | DHN_DRAWZERO, m_iHealth, 255, 255, 255, 0.80f);
			return;
		}

		SPR_Set(gHUD.GetSprite(m_HUD_cross), r, g, b);
		SPR_DrawAdditive(0, x, y, &gHUD.GetSpriteRect(m_HUD_cross));

		// cs1.6 用 spr 原生大小(与官方 HUD 一致)，csgo 用缩小字号；偏移按同一比例算，避免数字与图标错位
		float ns = gHUD.m_csgohud->value ? 0.80f : 1.0f;
		x = CrossWidth + (int)( HealthWidth * ns / 2 );

		x = DrawUtils::DrawHudNumberScaled(x, y, DHN_3DIGITS | DHN_DRAWZERO, m_iHealth, r, g, b, ns);
		//x = DrawUtils::DrawHudNumber2(x, y, m_iHealth, r, g, b);

		

		if (gHUD.m_csgohud->value)
		{
			float f = (float)m_iHealth / (float)m_iMaxHealth;
			x = DrawBar(x + HealthWidth / 2, y + 2.5, HealthWidth * 5, HealthHeight * 0.8, f, r, g, b, a); //  height 20 number 25
		}

	}
}

int CHudHealth::DrawBar(int x, int y, int width, int height, float f, int& r, int& g, int& b, int& a)
{

	f = bound(0, f, 1);
	int w = f * width;
	if (f > 0.25)
	{
		// Always show at least one pixel if we have ammo.
		FillRGBA(x, y, w, height, r, g, b, a);
		x += w;
		width -= w;
	}
	else
	{
		if (w <= 0)
			w = 1;
		FillRGBA(x, y, w, height, r, g, b, a);
		x += w;
		width -= w;
	}

	return (x + width);
}

void CHudHealth::CalcDamageDirection( Vector vecFrom )
{
	Vector	forward, right, up;
	float	side, front, flDistToTarget;

	if( vecFrom.IsNull() )
	{
		for( int i = 0; i < 4; i++ )
			m_fAttack[i] = 0;
		return;
	}

	// 记录攻击者世界坐标，供新 HUD 的指北针提示逐帧重算方位
	m_vecDamageFrom = vecFrom;
	m_flDamageTime = gHUD.m_flTime;

	vecFrom = vecFrom - gHUD.m_vecOrigin;
	flDistToTarget = vecFrom.Length();
	vecFrom = vecFrom.Normalize();
	AngleVectors (gHUD.m_vecAngles, forward, right, up);

	front = DotProduct (vecFrom, right);
	side = DotProduct (vecFrom, forward);

	if (flDistToTarget <= 50)
	{
		for( int i = 0; i < 4; i++ )
			m_fAttack[i] = 1;
	}
	else
	{
		if (side > EPSILON)
			m_fAttack[0] = max(m_fAttack[0], side);
		if (side < -EPSILON)
			m_fAttack[1] = max(m_fAttack[1], 0 - side );
		if (front > EPSILON)
			m_fAttack[2] = max(m_fAttack[2], front);
		if (front < -EPSILON)
			m_fAttack[3] = max(m_fAttack[3], 0 - front );
	}
}

// ── 老 HUD：原版 pain spr 逻辑 ─────────────────────────────────────────────
void CHudHealth::DrawPain(float flTime)
{
	// 新 HUD（安卓/CSO 面板）用独立的 damage_indicator.tga 指北针提示
	if( gHUD.m_androidhud && gHUD.m_androidhud->value && gHUD.m_iModRunning < MOD_ZB1 )
	{
		DrawPainNewHud( flTime );
		return;
	}

	if (m_fAttack[0] == 0 &&
		m_fAttack[1] == 0 &&
		m_fAttack[2] == 0 &&
		m_fAttack[3] == 0)
		return;

	float a, fFade = gHUD.m_flTimeDelta * 2;

	for( int i = 0; i < 4; i++ )
	{
		if( m_fAttack[i] > EPSILON )
		{
			a = max( m_fAttack[i], 0.5f );

			SPR_Set( m_hSprite, 255 * a, 255 * a, 255 * a);
			SPR_DrawAdditive( i, m_vAttackPos[i].x, m_vAttackPos[i].y, NULL );
			m_fAttack[i] = max( 0.0f, m_fAttack[i] - fFade );
		}
		else
			m_fAttack[i] = 0;
	}
}

// ── 新 HUD：damage_indicator.tga 指北针受击提示 ────────────────────────────
// 贴图 227×227，橙色弧只占上方一块（bbox 56,3-187,59）：
// 整图以准心（屏幕中心）为轴旋转，弧就沿圆周指到攻击者所在的真实方位，
// 玩家转身 / 攻击者走位时都会实时跟着转，而不是原版那样只吸附四个正方向。
void CHudHealth::DrawPainNewHud(float flTime)
{
	bool  bTrack = ( cl_pain_track && cl_pain_track->value != 0.0f );
	float trackTime = ( cl_pain_track_time && cl_pain_track_time->value > 0.1f ) ? cl_pain_track_time->value : 2.0f;
	float alive = gHUD.m_flTime - m_flDamageTime;
	bool  bHaveTex = ( m_texPainIndicator && m_texPainIndicator->valid() );
	bool  bTracked = bTrack && bHaveTex && m_flDamageTime > 0.0f &&
					!m_vecDamageFrom.IsNull() && alive >= 0.0f && alive < trackTime;

	if( bTracked )
	{
		// 攻击者相对玩家当前视角的方位（世界 yaw 与 +x 同起算、逆时针为正）
		Vector toA = m_vecDamageFrom - gHUD.m_vecOrigin;
		float worldYaw = (float)( atan2( toA.y, toA.x ) * ( 180.0f / M_PI ) );
		float rel = worldYaw - gHUD.m_vecAngles[1];

		float scr = -rel;			// 屏幕角：自正上方起顺时针为正
		while( scr >  180.0f ) scr -= 360.0f;
		while( scr < -180.0f ) scr += 360.0f;

		// 渐变消失：整段时间内从全亮平滑衰减到 0，没有"保底亮度"，
		// 用 smoothstep 让收尾更柔（先慢后快再慢），到期时正好完全透明
		float t   = alive / trackTime;
		float fade = 1.0f - t;
		if( fade <= 0.0f )
			return;
		float amt = fade * fade * ( 3.0f - 2.0f * fade );

		float rad = scr * (float)( M_PI / 180.0f );
		float s = sinf( rad ), cs0 = cosf( rad );

		float shortSide = ( ScreenWidth < ScreenHeight ) ? ScreenWidth : ScreenHeight;
		float sizeK = ( cl_pain_size && cl_pain_size->value > 0.05f && cl_pain_size->value < 2.0f )
					 ? cl_pain_size->value : 0.50f;
		float L = shortSide * sizeK;			// 整图显示边长
		float offR = ( cl_pain_radius && cl_pain_radius->value > 0.0f && cl_pain_radius->value < 0.48f )
					 ? shortSide * cl_pain_radius->value : 0.0f;
		float offY = ( cl_pain_y && cl_pain_y->value != 0.0f ) ? ScreenHeight * cl_pain_y->value : 0.0f;

		// 图心固定在屏幕中心（准心）；offR/offY 只是可选微调
		float cx = ScreenWidth  * 0.5f + s * offR;
		float cy = ScreenHeight * 0.5f - cs0 * offR + offY;

		// 受击四分量照旧衰减，避免后续静态分支重复画
		float fFade = gHUD.m_flTimeDelta * 2;
		for( int i = 0; i < 4; i++ )
			m_fAttack[i] = max( 0.0f, m_fAttack[i] - fFade );

		// 单图绕准心旋转：与 Draw2DQuad 走同一条 triAPI 路径（其余 HUD tga 也用它），
		// 只是把四个顶点按角度旋转后提交，因此坐标同样是屏幕像素
		float hw = L * 0.5f, hh = L * 0.5f;
		float cs = cosf( rad ), sn = sinf( rad );

		static const float ux[4] = { -1.0f, 1.0f,  1.0f, -1.0f };
		static const float uy[4] = { -1.0f, -1.0f, 1.0f,  1.0f };
		static const float tu[4] = {  0.0f, 1.0f,  1.0f,  0.0f };
		static const float tv[4] = {  0.0f, 0.0f,  1.0f,  1.0f };

		// pTriAPI 是像素空间，而 ScreenWidth/Height 是 HUD 逻辑空间，
		// Draw2DQuadScaled 内部正是靠乘 gHUD.m_flScale 对齐的；旋转顶点必须自己乘，
		// 否则在 retina 屏上会画到屏幕左上约 1/scale 的位置
		float hudScale = gHUD.m_flScale;

		gEngfuncs.pTriAPI->CullFace( TRI_NONE );
		gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
		m_texPainIndicator->Bind();
		// 顶点色直接染色成红色（不改 tga 本身）：红乘原图橙白，压出偏红的效果
		gEngfuncs.pTriAPI->Color4ub( 255, 48, 48, (unsigned char)( amt * 255.0f ) );
		gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		for( int i = 0; i < 4; i++ )
		{
			float px = ux[i] * hw;
			float py = uy[i] * hh;
			gEngfuncs.pTriAPI->TexCoord2f( tu[i], tv[i] );
			gEngfuncs.pTriAPI->Vertex3f( ( cx + px * cs - py * sn ) * hudScale,
										( cy + px * sn + py * cs ) * hudScale, 0.0f );
		}
		gEngfuncs.pTriAPI->End();
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
		return;
	}

	// 没装 tga / 追踪到期 / 近身范围伤害 → 退回原版四边静态摆放
	// 但必须真的有过受击记录，否则残留值会在新图/复活后凭空弹图标
	if( m_flDamageTime <= 0.0f )
		return;
	if( m_fAttack[0] == 0 && m_fAttack[1] == 0 && m_fAttack[2] == 0 && m_fAttack[3] == 0 )
		return;
	if( !m_hSprite )
		return;

	float a, fFade = gHUD.m_flTimeDelta * 2;
	for( int i = 0; i < 4; i++ )
	{
		if( m_fAttack[i] > EPSILON )
		{
			a = max( m_fAttack[i], 0.5f );
			SPR_Set( m_hSprite, 255 * a, 255 * a, 255 * a );
			SPR_DrawAdditive( i, m_vAttackPos[i].x, m_vAttackPos[i].y, NULL );
			m_fAttack[i] = max( 0.0f, m_fAttack[i] - fFade );
		}
		else
			m_fAttack[i] = 0;
	}
}

void CHudHealth::DrawDamage(float flTime)
{
	int r, g, b, a;

	if (!m_bitsDamage)
		return;

	DrawUtils::UnpackRGB(r,g,b, RGB_YELLOWISH);
	
	a = (int)( fabs(sin(flTime*2)) * 256.0);

	DrawUtils::ScaleColors(r, g, b, a);
	size_t i;
	// Draw all the items
	for (i = 0; i < NUM_DMG_TYPES; i++)
	{
		if (m_bitsDamage & giDmgFlags[i])
		{
			DAMAGE_IMAGE *pdmg = &m_dmg[i];
			SPR_Set(gHUD.GetSprite(m_HUD_dmg_bio + i), r, g, b );
			SPR_DrawAdditive(0, pdmg->x, pdmg->y, &gHUD.GetSpriteRect(m_HUD_dmg_bio + i));
		}
	}


	// check for bits that should be expired
	for ( i = 0; i < NUM_DMG_TYPES; i++ )
	{
		DAMAGE_IMAGE *pdmg = &m_dmg[i];

		if ( m_bitsDamage & giDmgFlags[i] )
		{
			pdmg->fExpire = min( flTime + DMG_IMAGE_LIFE, pdmg->fExpire );

			if ( pdmg->fExpire <= flTime		// when the time has expired
				 && a < 40 )						// and the flash is at the low point of the cycle
			{
				pdmg->fExpire = 0;

				int y = pdmg->y;
				pdmg->x = pdmg->y = 0;

				// move everyone above down
				for (size_t j = 0; j < NUM_DMG_TYPES; j++)
				{
					pdmg = &m_dmg[j];
					if ((pdmg->y) && (pdmg->y < y))
						pdmg->y += giDmgHeight;

				}

				m_bitsDamage &= ~giDmgFlags[i];  // clear the bits
			}
		}
	}
}


void CHudHealth::UpdateTiles(float flTime, long bitsDamage)
{	
	DAMAGE_IMAGE *pdmg;

	// Which types are new?
	long bitsOn = ~m_bitsDamage & bitsDamage;
	
	for (size_t i = 0; i < NUM_DMG_TYPES; i++)
	{
		pdmg = &m_dmg[i];

		// Is this one already on?
		if (m_bitsDamage & giDmgFlags[i])
		{
			pdmg->fExpire = flTime + DMG_IMAGE_LIFE; // extend the duration
			if (!pdmg->fBaseline)
				pdmg->fBaseline = flTime;
		}

		// Are we just turning it on?
		if (bitsOn & giDmgFlags[i])
		{
			// put this one at the bottom
			pdmg->x = giDmgWidth/8;
			pdmg->y = ScreenHeight - giDmgHeight * 2;
			pdmg->fExpire=flTime + DMG_IMAGE_LIFE;
			
			// move everyone else up
			for (size_t j = 0; j < NUM_DMG_TYPES; j++)
			{
				if (j == i)
					continue;

				pdmg = &m_dmg[j];
				if (pdmg->y)
					pdmg->y -= giDmgHeight;

			}
			pdmg = &m_dmg[i];
		}
	}

	// damage bits are only turned on here;  they are turned off when the draw time has expired (in DrawDamage())
	m_bitsDamage |= bitsDamage;
}


int CHudHealth :: MsgFunc_ClCorpse(const char *pszName, int iSize, void *pbuf)
{
#if 0
	BufferReader reader(pbuf, iSize);

	char szModel[64];

	char *pModel = reader.ReadString();
	Vector origin;
	origin.x = reader.ReadLong() / 128.0f;
	origin.y = reader.ReadLong() / 128.0f;
	origin.z = reader.ReadLong() / 128.0f;
	Vector angles;
	angles.x = reader.ReadCoord();
	angles.y = reader.ReadCoord();
	angles.z = reader.ReadCoord();
	float delay = reader.ReadLong() / 100.0f;
	int sequence = reader.ReadByte();
	int classID = reader.ReadByte();
	int teamID = reader.ReadByte();
	int playerID = reader.ReadByte();

	if( !cl_minmodels->value )
	{
		if( !strstr(pModel, "models/") )
		{
			snprintf(szModel, sizeof(szModel), "models/player/%s/%s.mdl", pModel, pModel );
		}
	}
	else if( teamID == 1 ) // terrorists
	{
		int modelidx = cl_min_t->value;
		if( BIsValidTModelIndex(modelidx) )
			strncpy(szModel, sPlayerModelFiles[modelidx], sizeof(szModel));
		else strncpy(szModel, sPlayerModelFiles[1], sizeof(szModel) ); // set leet.mdl
	}
	else if( teamID == 2 ) // ct
	{
		int modelidx = cl_min_ct->value;

		if( g_PlayerExtraInfo[playerID].vip )
			strncpy( szModel, sPlayerModelFiles[3], sizeof(szModel) ); // vip.mdl
		else if( BIsValidCTModelIndex( modelidx ) )
			strncpy( szModel, sPlayerModelFiles[ modelidx ], sizeof(szModel));
		else strncpy( szModel, sPlayerModelFiles[2], sizeof(szModel) ); // gign.mdl
	}
	else strncpy( szModel, sPlayerModelFiles[0], sizeof(szModel) ); // player.mdl

	CreateCorpse( &origin, &angles, szModel, delay, sequence, classID );
#endif
   return 0;
}

/*
============
CL_IsDead

Returns 1 if health is <= 0
============
*/
bool CL_IsDead()
{
	if( gHUD.m_Health.m_iHealth <= 0 )
		return true;
	return false;
}
