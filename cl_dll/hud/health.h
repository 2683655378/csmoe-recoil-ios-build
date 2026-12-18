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
#pragma once
constexpr int DMG_IMAGE_LIFE = 2;	// seconds that image is up
constexpr int DMG_IMAGE_POISON = 0;
constexpr int DMG_IMAGE_ACID = 1;
constexpr int DMG_IMAGE_COLD = 2;
constexpr int DMG_IMAGE_DROWN = 3;
constexpr int DMG_IMAGE_BURN = 4;
constexpr int DMG_IMAGE_NERVE = 5;
constexpr int DMG_IMAGE_RAD = 6;
constexpr int DMG_IMAGE_SHOCK = 7;
//tf defines
constexpr int DMG_IMAGE_CALTROP = 8;
constexpr int DMG_IMAGE_TRANQ = 9;
constexpr int DMG_IMAGE_CONCUSS = 10;
constexpr int DMG_IMAGE_HALLUC = 11;
constexpr size_t NUM_DMG_TYPES = 12;
// instant damage

struct DAMAGE_IMAGE
{
	float fExpire;
	float fBaseline;
	int	x, y;
};
	
//
//-----------------------------------------------------
//
class CHudHealth: public CHudBase
{
public:
	virtual int Init( void );
	virtual int VidInit( void );
	virtual int Draw(float fTime);
	virtual void Reset( void );
	int DrawBar(int x, int y, int width, int height, float f, int& r, int& g, int& b, int& a);
	int MsgFunc_Health(const char *pszName,  int iSize, void *pbuf);
	int MsgFunc_Damage(const char *pszName,  int iSize, void *pbuf);
	int MsgFunc_ScoreAttrib(const char *pszName,  int iSize, void *pbuf);
	int MsgFunc_ClCorpse(const char *pszName,  int iSize, void *pbuf);

	int m_iHealth;
	int m_iMaxHealth;
	int m_HUD_dmg_bio;
	int m_HUD_cross;
	//float m_fAttackFront, m_fAttackRear, m_fAttackLeft, m_fAttackRight;
	float m_fAttack[4];
	void GetPainColor(int &r, int &g, int &b , int &a);
	float m_fFade;
private:
	void DrawPain( float fTime );
	void DrawPainNewHud( float fTime );	// 新 HUD：damage_indicator.tga 指北针受击提示
	void DrawDamage( float fTime );
	void DrawHealthBar( float flTime );
	void CalcDamageDirection( Vector vecFrom );
	void UpdateTiles( float fTime, long bits );
	void DrawPlayerLocation( void );

	HSPRITE m_hSprite;
	HSPRITE m_hDamage;
	Vector2D m_vAttackPos[4];
	Vector   m_vecDamageFrom;		// 最近一次受击的攻击者世界坐标
	float    m_flDamageTime;		// 最近一次受击时间
	DAMAGE_IMAGE m_dmg[NUM_DMG_TYPES];
	float m_flTimeFlash;
	int	m_bitsDamage;
	cvar_t *cl_radartype;

	UniqueTexture m_texPainIndicator;	// gfx/vgui/damage_indicator.tga（227×227，弧在上方）
	cvar_t *cl_pain_track;			// 1 = 指北针追踪（跟随攻击者方位）
	cvar_t *cl_pain_track_time;		// 追踪持续秒数
	cvar_t *cl_pain_size;			// 图宽（屏幕短边比例）
	cvar_t *cl_pain_radius;			// 图中心离准心的偏移（短边比例，0 = 正对中心）
	cvar_t *cl_pain_y;				// 垂直微调（屏高比例）
	UniqueTexture m_pTexture_Black;
	UniqueTexture m_texHealthBg;	// 安卓 gfx/vgui/indicator
	UniqueTexture m_texHealthSeg[10];	// health_1..health_10 分段竖条
	UniqueTexture m_texHealthPanel;	// 安卓 gfx/vgui/health_bg 横条（含 HP 字样）
};
