#ifndef VGUI_HUD_RADAR_H
#define VGUI_HUD_RADAR_H

#ifdef _WIN32
#pragma once
#endif

#include "hud_sub.h"
#include "com_model.h"

#include "r_texture.h"

#ifndef MAX_HOSTAGES
#define MAX_HOSTAGES 24
#endif

class CHudRadarModern : public IBaseHudSub
{
public:
	CHudRadarModern(void);

public:
	int VidInit(void) override;
	void Reset(void) override;
	void Think(void) override;
	int Draw(float time) override;
	void InitHUDData() override;

	void BuildHostageList(void);
	bool IsValidEntity(cl_entity_s *pEntity);
	bool CalcPoint(float *origin, int &screenX, int &screenY, int &scale);
	void DrawSprite(int x, int y, HSPRITE hspr, float yaw, int scale, int r, int g, int b, int a);

	// ── Cross Strike 风格雷达面板：radar_north / pointing_player / siteA / siteB ──
	// 通用：以 (cx,cy) 为中心、按 angleRad 旋转绘制一张 vgui 贴图（TransAlpha）
	void DrawRadarTex(SharedTexture &tex, float cx, float cy, float halfW, float halfH,
		float angleRad, float r, float g, float b, float a);
	// 世界坐标 → 雷达面板局部坐标；超出圆盘时沿射线钳到盘边（以 clamped 标记）
	bool CalcSitePoint(float *origin, float &outX, float &outY, bool &clamped);
	void DrawBombSites(float wide, float tall);
	void DrawRadarPanelBase(float wide, float tall);
	void DrawRadarNorth(float wide, float tall);

	bool Available() const { return m_MapSprite != nullptr; }
	// 面板本身的贴图（pointing_player 圆盘）在不在：在就一直走 CF 雷达，
	// 与有没有 overview 地图 txt 无关
	bool PanelReady() const { return m_texPointingPlayer && m_texPointingPlayer->valid(); }

public:
	cvar_t *cl_newradar_size;
	cvar_t *cl_newradar_r;
	cvar_t *cl_newradar_g;
	cvar_t *cl_newradar_b;
	cvar_t *cl_newradar_a;

private:
	float m_flNextBuild;
	struct cl_entity_s *m_pHostages[MAX_HOSTAGES + 1];
	bool m_bCanRenderMapSprite;
	int m_iLastWide;

private:
	HSPRITE m_hsprPlayer;
	HSPRITE m_hsprPlayerBlue;
	HSPRITE m_hsprPlayerRed;
	HSPRITE m_hsprPlayerDead;
	HSPRITE m_hsprPlayerVIP;
	HSPRITE m_hsprPlayerC4;
	HSPRITE m_hsprBackPack;
	HSPRITE m_hsprCamera;
	HSPRITE m_hsprRadio;
	HSPRITE m_hsprC4;
	HSPRITE m_hsprHostage;

private:
	int m_HUD_radar;
	int m_HUD_radaropaque;

private:
	wrect_t *m_hrad;
	wrect_t *m_hradopaque;
	HSPRITE m_hRadar;
	HSPRITE m_hRadaropaque;

private:
	CClientSprite m_hRadarSupplybox;

	// Thanks to crsky
	struct overview_t {
		char map[64];
		float zoom;
		float originX;
		float originY;
		bool rotated;
		char image[256];
	};
	bool LoadOverviewInfo(const char* fileName, overview_t* data);

	float m_flNorthAngle = 0.0f;		// 指北针当前角度（弹簧跟随，带惯性）
	float m_flNorthVel   = 0.0f;		// 指北针角速度
	float m_flLastNorthTime = 0.0f;		// 上一帧时间，用于按真实 dt 做阻尼
	SharedTexture m_texPoint;			// gfx/vgui/point：玩家位置点（白菱形）
	SharedTexture m_texPointingAt;		// gfx/vgui/pointing_at：玩家朝向（白水滴）
	SharedTexture m_texRadarNorth;		// gfx/vgui/radar_north：指北针
	SharedTexture m_texPointingPlayer;	// gfx/vgui/pointing_player：圆盘 + 视野扇形 + 中心箭头
	SharedTexture m_texSiteA;			// gfx/vgui/siteA：A 点标记
	SharedTexture m_texSiteB;			// gfx/vgui/siteB：B 点标记

	overview_t m_OverviewData;
	model_t *m_MapSprite;
	void LoadMapSprites(void);
};

#endif