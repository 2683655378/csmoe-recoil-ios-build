
#include "hud.h"

#include "cl_util.h"
#include "parsemsg.h"
#include "com_model.h"
#include <triangleapi.h>
#include <cl_entity.h>
#include <ref_params.h>
#include "gamemode/mods_const.h"
#include "hud_radar_modern.h"
#include "draw_util.h"

#include <string>

#if 1
#define USE_HOSTAGEENTITY
#endif

#ifndef M_PI
#define M_PI		3.14159265358979323846	// matches value in gcc v2 math.h
#endif

CHudRadarModern::CHudRadarModern(void) : m_OverviewData()
{
	m_bCanRenderMapSprite = false;
	m_iLastWide = 0;

	m_bCanRenderMapSprite = false;
	m_iLastWide = 0;

	cl_newradar_size = CVAR_CREATE("cl_newradar_size", "0.175", FCVAR_ARCHIVE);
	cl_newradar_r = CVAR_CREATE("cl_newradar_r", "1", FCVAR_ARCHIVE);
	cl_newradar_g = CVAR_CREATE("cl_newradar_g", "1", FCVAR_ARCHIVE);
	cl_newradar_b = CVAR_CREATE("cl_newradar_b", "1", FCVAR_ARCHIVE);
	cl_newradar_a = CVAR_CREATE("cl_newradar_a", "0.75", FCVAR_ARCHIVE);

}

int CHudRadarModern::VidInit(void)
{
	m_hsprPlayer = SPR_Load("sprites/iplayer.spr");
	m_hsprPlayerBlue = SPR_Load("sprites/iplayerblue.spr");
	m_hsprPlayerRed = SPR_Load("sprites/iplayerred.spr");
	m_hsprPlayerDead = SPR_Load("sprites/iplayerdead.spr");
	m_hsprPlayerC4 = SPR_Load("sprites/iplayerc4.spr");
	m_hsprPlayerVIP = SPR_Load("sprites/iplayervip.spr");
	m_hsprBackPack = SPR_Load("sprites/ibackpack.spr");
	m_hsprCamera = SPR_Load("sprites/camera.spr");
	m_hsprRadio = SPR_Load("sprites/iradio.spr");
	m_hsprC4 = SPR_Load("sprites/ic4.spr");
	m_hsprHostage = SPR_Load("sprites/ihostage.spr");

	m_HUD_radar = gHUD.GetSpriteIndex("radar");
	m_HUD_radaropaque = gHUD.GetSpriteIndex("radaropaque");

	m_hRadarSupplybox.SetSpriteByName("radar_item");

	m_hrad = &gHUD.GetSpriteRect(m_HUD_radar);
	m_hradopaque = &gHUD.GetSpriteRect(m_HUD_radaropaque);

	m_hrad->left = 0;
	m_hrad->top = 0;
	m_hrad->right = 128;
	m_hrad->bottom = 128;

	m_hradopaque->left = 0;
	m_hradopaque->top = 0;
	m_hradopaque->right = 128;
	m_hradopaque->bottom = 128;

	m_hRadar = gHUD.GetSprite(m_HUD_radar);
	m_hRadaropaque = gHUD.GetSprite(m_HUD_radaropaque);

	// Cross Strike 风格雷达面板的四张贴图（gfx/vgui 下，随资源包放到设备 csmoe/gfx/vgui/）
	R_InitTexture(m_texRadarNorth, "gfx/vgui/radar_north");
	R_InitTexture(m_texPoint, "gfx/vgui/point");
	R_InitTexture(m_texPointingAt, "gfx/vgui/pointing_at");
	R_InitTexture(m_texPointingPlayer, "gfx/vgui/pointing_player");
	R_InitTexture(m_texSiteA, "gfx/vgui/siteA");
	R_InitTexture(m_texSiteB, "gfx/vgui/siteB");
	return 1;
}

void CHudRadarModern::Reset(void)
{
	for (int i = 1; i <= MAX_HOSTAGES; i++)
		m_pHostages[i] = NULL;

	if (strcmp(m_OverviewData.map, gEngfuncs.pfnGetLevelName()))
	{
		// update level overview if level changed
		std::string map = gEngfuncs.pfnGetLevelName();
		map.erase(map.rfind('.'));
		map.erase(0, map.find_last_of("/\\") + 1);
		LoadOverviewInfo((std::string("overviews/") + std::move(map) + ".txt").c_str(), &m_OverviewData);
		LoadMapSprites();
	}

}

void CHudRadarModern::Think(void)
{

}

void CHudRadarModern::LoadMapSprites(void)
{
	// right now only support for one map layer
	if (m_OverviewData.image[0])
	{
		m_MapSprite = gEngfuncs.LoadMapSprite(m_OverviewData.image);
	}
	else
		m_MapSprite = NULL; // the standard "unknown map" sprite will be used instead
}

bool CHudRadarModern::LoadOverviewInfo(const char* fileName, overview_t* data)
{
	char* buffer = (char*)gEngfuncs.COM_LoadFile((char*)fileName, 5, nullptr);
	if (!buffer) {
		return false;
	}
	char* parsePos = buffer;
	char token[128];
	bool parseSuccess = false;
	while (true) {
		parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
		if (!parsePos) {
			break;
		}
		if (!stricmp(token, "global")) {
			parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
			if (!parsePos) {
				goto error;
			}
			if (strcmp(token, "{")) {
				goto error;
			}
			while (true) {
				parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
				if (!parsePos) {
					goto error;
				}
				if (!stricmp(token, "zoom")) {
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
					data->zoom = atof(token);
				}
				else if (!stricmp(token, "origin")) {
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
					data->originX = atof(token);
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
					data->originY = atof(token);
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
				}
				else if (!stricmp(token, "rotated")) {
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
					data->rotated = atoi(token) != 0;
				}
				else if (!stricmp(token, "}")) {
					break;
				}
				else {
					goto error;
				}
			}
		}
		else if (!stricmp(token, "layer")) {
			parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
			if (!parsePos) {
				goto error;
			}
			if (strcmp(token, "{")) {
				goto error;
			}
			while (true) {
				parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
				if (!stricmp(token, "image")) {
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
					strcpy(data->image, token);
				}
				else if (!stricmp(token, "height")) {
					parsePos = gEngfuncs.COM_ParseFile(parsePos, token);
				}
				else if (!stricmp(token, "}")) {
					break;
				}
				else {
					goto error;
				}
			}
		}
		else {
			goto error;
		}
	}
	parseSuccess = true;
error:
	if (buffer) {
		gEngfuncs.COM_FreeFile(buffer);
	}

	strncpy(data->map, gEngfuncs.pfnGetLevelName(), sizeof(data->map));
	return parseSuccess;
}

int CHudRadarModern::Draw(float time)
{
	if (!gHUD.m_pCvarDraw->value)
		return 0;

	if (gHUD.m_iIntermission || gEngfuncs.IsSpectateOnly())
		return 0;

	if ((gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH) || g_iUser1)
		return 0;

	if (!(!gHUD.m_fPlayerDead))
		return 0;

	if (!(g_iTeamNumber == TEAM_CT || g_iTeamNumber == TEAM_TERRORIST))
		return 0;
	const int idx = gEngfuncs.GetLocalPlayer()->index;
	if (g_PlayerExtraInfo[idx].dead == true)
		return 0;

#ifdef USE_HOSTAGEENTITY
	if (gHUD.m_flTime > m_flNextBuild)
	{
		BuildHostageList();
		m_flNextBuild = gHUD.m_flTime + 1.0;
	}
#endif

	int sx, sy, wide, tall;
	sx = sy = 0;
	tall = wide = cl_newradar_size->value * ScreenWidth * gHUD.m_flScale;
	
	// 没有 overview 地图就是一张空的圆盘，其余（圆环/A-B/队友点/中心箭头）照常画
	if (m_MapSprite)
	{
		float angles, xTemp, yTemp, viewzoom;
		float screenaspect, xs, ys, xStep, yStep, x, y, z;
		int ix, iy, i, xTiles, yTiles, frame, numframes;
		float xUpStep, yUpStep, xRightStep, yRightStep;
		float xIn, yIn, xOut, yOut;

		viewzoom = 10.0;

		i = m_MapSprite->numframes / (4 * 3);
		i = sqrt(float(i));

		xTiles = i * 4;
		yTiles = i * 3;

		screenaspect = 4.0f / 3.0f;
		angles = (gHUD.m_vecAngles[1] + 90.0) * (M_PI / 180.0);
		xs = gHUD.m_Spectator.m_OverviewData.origin[0];
		ys = gHUD.m_Spectator.m_OverviewData.origin[1];
		z = 0;

		frame = 0;
		numframes = m_MapSprite->numframes;

		if (m_OverviewData.rotated)
		{
			angles -= M_PI / 2.0;
			xTemp = 3 + gHUD.m_Spectator.m_OverviewData.zoom * (1.0 / 1024.0) * ys - (1.0 / 1024) * gHUD.m_Spectator.m_OverviewData.zoom * gHUD.m_vecOrigin[1];
			yTemp = -(-4 + gHUD.m_Spectator.m_OverviewData.zoom * (1.0 / 1024.0) * xs - (1.0 / 1024) * gHUD.m_Spectator.m_OverviewData.zoom * gHUD.m_vecOrigin[0]);
		}
		else
		{
			xTemp = 3 + gHUD.m_Spectator.m_OverviewData.zoom * (1.0 / 1024.0) * xs - (1.0 / 1024) * gHUD.m_Spectator.m_OverviewData.zoom * gHUD.m_vecOrigin[0];
			yTemp = 4 + gHUD.m_Spectator.m_OverviewData.zoom * (1.0 / 1024.0) * ys - (1.0 / 1024) * gHUD.m_Spectator.m_OverviewData.zoom * gHUD.m_vecOrigin[1];
		}

		xStep = (2 * 4096.0f / viewzoom) / xTiles;
		yStep = -(2 * 4096.0f / (viewzoom * screenaspect)) / yTiles;

		xUpStep = cos(angles + (M_PI / 2)) * yStep;
		yUpStep = sin(angles + (M_PI / 2)) * yStep;
		xRightStep = cos(angles) * xStep;
		yRightStep = sin(angles) * xStep;

		xOut = wide * 0.5 - (xTemp * xRightStep) - (yTemp * xUpStep);
		yOut = tall * 0.5 - (xTemp * yRightStep) - (yTemp * yUpStep);

		//glScissor(x, ScreenHeight - tall - y, wide, tall);
		//glEnable(GL_SCISSOR_TEST);
		if (g_iXash)
			gRenderAPI.GL_Scissor(1, sx, TrueHeight - tall - sy, wide, tall);

		gEngfuncs.pTriAPI->RenderMode(kRenderTransTexture);
		gEngfuncs.pTriAPI->CullFace(TRI_NONE);
		gEngfuncs.pTriAPI->Color4f(cl_newradar_r->value, cl_newradar_g->value, cl_newradar_b->value, cl_newradar_a->value);

		// 圆形裁剪：overview 不再铺成方形，只绘制落在 pointing_player 盘面内的部分
		const float clipCx = wide * 0.5f;
		const float clipCy = tall * 0.5f;
		const float clipR  = wide * 0.42f;		// 略小于 radar_north 外框半径 0.45wide，不压框线
		const float clipR2 = clipR * clipR;

		// 细分密度按 tile 的屏幕尺寸自适应，约 6px 一格，锯齿看不出来
		float tilePx = sqrtf(xRightStep * xRightStep + yRightStep * yRightStep);
		int subDiv = (int)(tilePx / 6.0f);
		if (subDiv < 8)  subDiv = 8;
		if (subDiv > 40) subDiv = 40;

		for (ix = 0; ix < yTiles; ix++)
		{
			xIn = xOut;
			yIn = yOut;

			for (iy = 0; iy < xTiles; iy++)
			{
				x = xIn;
				y = yIn;

				if (frame >= numframes)
					break;

				// tile 四角到盘心的距离
				float c0x = x,                  c0y = y;
				float c1x = x + xRightStep,     c1y = y + yRightStep;
				float c2x = x + xRightStep + xUpStep, c2y = y + yRightStep + yUpStep;
				float c3x = x + xUpStep,        c3y = y + yUpStep;

				float d00 = (c0x - clipCx) * (c0x - clipCx) + (c0y - clipCy) * (c0y - clipCy);
				float d11 = (c1x - clipCx) * (c1x - clipCx) + (c1y - clipCy) * (c1y - clipCy);
				float d22 = (c2x - clipCx) * (c2x - clipCx) + (c2y - clipCy) * (c2y - clipCy);
				float d33 = (c3x - clipCx) * (c3x - clipCx) + (c3y - clipCy) * (c3y - clipCy);

				float dmin = d00, dmaxv = d00;
				if (d11 < dmin) dmin = d11;
				if (d11 > dmaxv) dmaxv = d11;
				if (d22 < dmin) dmin = d22;
				if (d22 > dmaxv) dmaxv = d22;
				if (d33 < dmin) dmin = d33;
				if (d33 > dmaxv) dmaxv = d33;

				if (dmin >= clipR2)
				{
					// 整块都在盘外，不画
					frame++;
					xIn += xUpStep;
					yIn += yUpStep;
					continue;
				}

				gEngfuncs.pTriAPI->SpriteTexture(m_MapSprite, frame);

				if (dmaxv <= clipR2)
				{
					// 整块都在盘内，一次画完
					gEngfuncs.pTriAPI->Begin(TRI_QUADS);
					gEngfuncs.pTriAPI->TexCoord2f(0, 0);
					gEngfuncs.pTriAPI->Vertex3f(c0x, c0y, 0.0);
					gEngfuncs.pTriAPI->TexCoord2f(0, 1);
					gEngfuncs.pTriAPI->Vertex3f(c1x, c1y, 0.0);
					gEngfuncs.pTriAPI->TexCoord2f(1, 1);
					gEngfuncs.pTriAPI->Vertex3f(c2x, c2y, 0.0);
					gEngfuncs.pTriAPI->TexCoord2f(1, 0);
					gEngfuncs.pTriAPI->Vertex3f(c3x, c3y, 0.0);
					gEngfuncs.pTriAPI->End();
				}
				else
				{
					// 跨盘边：细分后只画落在圆内的子格
					float du = 1.0f / subDiv;
					float dv = 1.0f / subDiv;

					for (int ga = 0; ga < subDiv; ga++)
					{
						float u0 = ga * du;
						float u1 = u0 + du;

						for (int gb = 0; gb < subDiv; gb++)
						{
							float v0 = gb * dv;
							float v1 = v0 + dv;

							float ax = x + u0 * xRightStep + v0 * xUpStep;
							float ay = y + u0 * yRightStep + v0 * yUpStep;
							float bx = x + u1 * xRightStep + v0 * xUpStep;
							float by = y + u1 * yRightStep + v0 * yUpStep;
							float cx2 = x + u1 * xRightStep + v1 * xUpStep;
							float cy2 = y + u1 * yRightStep + v1 * yUpStep;
							float dx2 = x + u0 * xRightStep + v1 * xUpStep;
							float dy2 = y + u0 * yRightStep + v1 * yUpStep;

							float mx = (ax + bx + cx2 + dx2) * 0.25f - clipCx;
							float my = (ay + by + cy2 + dy2) * 0.25f - clipCy;
							if (mx * mx + my * my > clipR2)
								continue;

							gEngfuncs.pTriAPI->Begin(TRI_QUADS);
							gEngfuncs.pTriAPI->TexCoord2f(v0, u0);
							gEngfuncs.pTriAPI->Vertex3f(ax, ay, 0.0);
							gEngfuncs.pTriAPI->TexCoord2f(v0, u1);
							gEngfuncs.pTriAPI->Vertex3f(bx, by, 0.0);
							gEngfuncs.pTriAPI->TexCoord2f(v1, u1);
							gEngfuncs.pTriAPI->Vertex3f(cx2, cy2, 0.0);
							gEngfuncs.pTriAPI->TexCoord2f(v1, u0);
							gEngfuncs.pTriAPI->Vertex3f(dx2, dy2, 0.0);
							gEngfuncs.pTriAPI->End();
						}
					}
				}

				frame++;
				xIn += xUpStep;
				yIn += yUpStep;
			}

			xOut += xRightStep;
			yOut += yRightStep;
		}
		//glDisable(GL_SCISSOR_TEST);
		if (g_iXash)
			gRenderAPI.GL_Scissor(0, 0, 0, 0, 0);
	}

	// 原来这里画的是方形黑描边（DrawOutlinedRect），圆形雷达下就是一圈方形黑边，已删除；
	// 边框改由 radar_north 的圆环承担。

	// Cross Strike 面板：圆盘垫底（半透明盘面，地图压在其上呈浅灰蓝调）
	DrawRadarPanelBase((float)wide, (float)tall);

	// TODO : localization

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
	gEngfuncs.pTriAPI->Color4f(1, 0.62745f, 0, 1.0f);

	struct model_s* model = (struct model_s*)gEngfuncs.GetSpritePointer(m_hsprCamera);
	gEngfuncs.pTriAPI->SpriteTexture(model, 0);
	
	float cameraScale = 2;
	int cameraWide = gEngfuncs.pfnSPR_Width(m_hsprCamera, 0) * cameraScale;
	int cameraHeight = gEngfuncs.pfnSPR_Height(m_hsprCamera, 0) * cameraScale;

	gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);
	gEngfuncs.pTriAPI->TexCoord2f(1, 1);
	gEngfuncs.pTriAPI->Vertex3f(wide / 2 + cameraWide * 0.7, tall / 2 - cameraHeight * 0.7, 0);
	gEngfuncs.pTriAPI->TexCoord2f(0, 0);
	gEngfuncs.pTriAPI->Vertex3f(wide / 2 - cameraWide * 0.7, tall / 2 - cameraHeight * 0.7, 0);
	gEngfuncs.pTriAPI->TexCoord2f(0, 1);
	gEngfuncs.pTriAPI->Vertex3f(wide / 2, tall / 2, 0);
	gEngfuncs.pTriAPI->End();

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);

	float flTime = gHUD.m_flTime;

	char szTeamName[MAX_TEAM_NAME];
	strcpy(szTeamName, g_PlayerExtraInfo[idx].teamname);

	for (int i = 0; i < MAX_CLIENTS + 1; i++)
	{
		if (i != 32 && (!g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0]))
			continue;

		if (strcmp(szTeamName, g_PlayerExtraInfo[i].teamname) || g_PlayerExtraInfo[i].dead)
			continue;

		int r, g, b;
		HSPRITE hspr = 0;
		HSPRITE hspr2 = 0;
		int scale = 8;
		float scale2 = 0.75;

		if (i == idx)
		{
		}
		else
		{
			if (g_PlayerExtraInfo[i].teamnumber == g_iTeamNumber)
			{
				if (g_iTeamNumber == TEAM_TERRORIST)
				{
					r = 255;
					g = 255;
					b = 255;
					hspr = m_hsprPlayerRed;

					if (g_PlayerExtraInfo[i].has_c4)
						hspr = m_hsprPlayerC4;
				}
				else if (g_iTeamNumber == TEAM_CT)
				{
					r = 255;
					g = 255;
					b = 255;
					hspr = m_hsprPlayerBlue;

					if (g_PlayerExtraInfo[i].vip)
						hspr = m_hsprPlayerVIP;
				}
			}
		}

		int rx, ry;
		float yaw = 0;

		if (i != 32)
		{
			if (hspr == 0)
				continue;

			cl_entity_t *ent = gEngfuncs.GetEntityByIndex(i);
			vec3_t *origin;
			bool valid;

			if (!IsValidEntity(ent))
			{
				valid = false;
				origin = &g_PlayerExtraInfo[i].origin;
			}
			else
			{
				valid = true;
				origin = &ent->origin;
			}

			if (!CalcPoint(*origin, rx, ry, scale))
			{
				if (valid)
					yaw = gHUD.m_vecAngles[1] - ent->angles[1];
			}

			// APK 配置：位置点用 point（白菱形），朝向用 pointing_at（白水滴，尖端指向该玩家朝向）
			float markSize = wide * 0.010f;

			// 不允许跑出 overview 圆：超出就沿射线钳到盘内，避免标记压在圆环上
			float ecx = wide * 0.5f, ecy = tall * 0.5f;
			float edgeR = wide * 0.40f;
			float vx = rx - ecx, vy = ry - ecy;
			float vd = sqrtf(vx * vx + vy * vy);
			if (vd > edgeR)
			{
				float k = edgeR / (vd > 0.001f ? vd : 1.0f);
				rx = ecx + vx * k;
				ry = ecy + vy * k;
			}

			float tr = 1.0f, tg = 1.0f, tb = 1.0f;

			if (g_PlayerExtraInfo[i].has_c4)		{ tr = 1.0f; tg = 0.30f; tb = 0.30f; }
			else if (g_PlayerExtraInfo[i].vip)		{ tr = 0.45f; tg = 1.0f; tb = 0.45f; }

			DrawRadarTex(m_texPoint, rx, ry, markSize, markSize, 0.0f, tr, tg, tb, 1.0f);
			DrawRadarTex(m_texPointingAt, rx, ry, markSize, markSize, yaw * (M_PI / 180.0f), tr, tg, tb, 1.0f);
		}

		if (g_PlayerExtraInfo[i].radarflashtime != -1.0 && flTime > g_PlayerExtraInfo[i].radarflashtime && g_PlayerExtraInfo[i].radarflashes > 0)
		{
			g_PlayerExtraInfo[i].radarflashtime = flTime + g_PlayerExtraInfo[i].radarflashtimedelta;
			g_PlayerExtraInfo[i].radarflashes--;
			g_PlayerExtraInfo[i].nextflash = !g_PlayerExtraInfo[i].nextflash;
		}

		if (g_PlayerExtraInfo[i].nextflash == true && g_PlayerExtraInfo[i].radarflashes > 0)
		{
			if (i == 32)
			{
				if (g_iTeamNumber == TEAM_TERRORIST)
				{
					r = 255;
					g = 255;
					b = 255;
					hspr = m_hsprBackPack;
					scale = scale * 1.5;

					if (g_PlayerExtraInfo[i].playerclass == 1)
						hspr = m_hsprC4;

					CalcPoint(g_PlayerExtraInfo[i].origin, rx, ry, scale);
					DrawSprite(rx, ry, hspr, yaw, scale, r, g, b, 255);
				}
			}
			else
			{
				r = 255;
				g = 255;
				b = 255;
				hspr = m_hsprRadio;

				cl_entity_t *ent = gEngfuncs.GetEntityByIndex(i);
				vec3_t *origin;
				bool valid;

				if (!IsValidEntity(ent))
				{
					valid = false;
					origin = &g_PlayerExtraInfo[i].origin;
				}
				else
				{
					valid = true;
					origin = &ent->origin;
				}

				if (!CalcPoint(*origin, rx, ry, scale))
				{
					if (valid)
						yaw = gHUD.m_vecAngles[1] - ent->angles[1];
				}

				DrawSprite(rx, ry, hspr, yaw, scale, r, g, b, 255);
			}
		}
	}

	
	if (gHUD.m_iModRunning == MOD_ZB2 || gHUD.m_iModRunning == MOD_ZB3)
	{
		if (g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].teamnumber == TEAM_CT)
		{
			for (int i = 0; i < MAX_HOSTAGES; i++)
			{
				if (g_HostageInfo[i].dead)
					continue;

				HSPRITE hspr = m_hRadarSupplybox.spr;
				int scale = 8;
				int rx, ry;
				float yaw = 0;

				cl_entity_t* ent = m_pHostages[i];
				vec3_t* origin;
				bool valid;

				if (!IsValidEntity(ent))
				{
					valid = false;
					origin = &g_HostageInfo[i].origin;
				}
				else
				{
					valid = true;
					origin = &ent->origin;
				}

				if (!CalcPoint(*origin, rx, ry, scale))
				{
					if (valid)
						yaw = gHUD.m_vecAngles[1] - ent->angles[1];
				}
				//DrawSprite(rx, ry, hspr, yaw, scale, 200, 200, 200, 255);
				SPR_Set(hspr, 133, 247, 255);
				SPR_DrawAdditive(0, rx, ry, &m_hRadarSupplybox.rect);
			}
		}
	}
	else
	{
		for (int i = 0; i <= MAX_HOSTAGES; i++)
		{
			if ((g_HostageInfo[i].dead) || (g_HostageInfo[i].radarflashtime == -1))
				continue;

			int r, g, b;
			HSPRITE hspr = 0;
			int scale = 8;
			int rx, ry;
			float yaw = 0;

			if (g_HostageInfo[i].radarflashtime != -1.0 && flTime > g_HostageInfo[i].radarflashtime && g_HostageInfo[i].radarflashes > 0)
			{
				g_HostageInfo[i].radarflashtime = flTime + g_PlayerExtraInfo[i].radarflashtimedelta;
				g_HostageInfo[i].radarflashes--;
				g_HostageInfo[i].nextflash = !g_HostageInfo[i].nextflash;
			}

			if (g_HostageInfo[i].nextflash && g_HostageInfo[i].radarflashes > 0)
			{
				r = 255;
				g = 255;
				b = 255;
				hspr = m_hsprHostage;

				if (g_HostageInfo[i].dead)
				{
					r = 255;
					g = 255;
					b = 255;
				}

				cl_entity_t* ent = m_pHostages[i];
				vec3_t* origin;
				bool valid;

				if (!IsValidEntity(ent))
				{
					valid = false;
					origin = &g_HostageInfo[i].origin;
				}
				else
				{
					valid = true;
					origin = &ent->origin;
				}

				if (!CalcPoint(*origin, rx, ry, scale))
				{
					if (valid)
						yaw = gHUD.m_vecAngles[1] - ent->angles[1];
				}

				DrawSprite(rx, ry, hspr, yaw, scale, r, g, b, 255);
			}
		}
	}
	

	// 先画 radar_north 外框，再画 A/B —— A/B 必须压在圆环之上，不能被外框盖住
	DrawRadarNorth((float)wide, (float)tall);
	DrawBombSites((float)wide, (float)tall);

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	return 1;
}


// ─────────────────────────────────────────────────────────────────────────────
// Cross Strike 风格雷达面板
//   pointing_player：盘面（半透明圆盘 + 视野扇形 + 中心箭头）
//   radar_north    ：指北针，随视角绕盘心旋转
//   siteA / siteB  ：A/B 下包点标记（坐标由服务端 BombSites 消息下发）
// ─────────────────────────────────────────────────────────────────────────────

void CHudRadarModern::DrawRadarTex(SharedTexture &tex, float cx, float cy, float halfW, float halfH,
	float angleRad, float r, float g, float b, float a)
{
	if (!tex || !tex->valid())
		return;

	float cs = cosf(angleRad), sn = sinf(angleRad);

	static const float ux[4] = { -1.0f, 1.0f,  1.0f, -1.0f };
	static const float uy[4] = { -1.0f, -1.0f, 1.0f,  1.0f };
	static const float tu[4] = {  0.0f, 1.0f,  1.0f,  0.0f };
	static const float tv[4] = {  0.0f, 0.0f,  1.0f,  1.0f };

	gEngfuncs.pTriAPI->CullFace(TRI_NONE);
	gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
	gEngfuncs.pTriAPI->Color4f(r, g, b, a);

	tex->Bind();

	gEngfuncs.pTriAPI->Begin(TRI_QUADS);
	for (int i = 0; i < 4; i++)
	{
		float dx = ux[i] * halfW;
		float dy = uy[i] * halfH;
		gEngfuncs.pTriAPI->TexCoord2f(tu[i], tv[i]);
		gEngfuncs.pTriAPI->Vertex3f(cx + dx * cs - dy * sn, cy + dx * sn + dy * cs, 0.0f);
	}
	gEngfuncs.pTriAPI->End();

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
}

// 世界坐标 → 雷达面板局部坐标（与地图瓦片同一套旋转公式）
bool CHudRadarModern::CalcSitePoint(float *origin, float &outX, float &outY, bool &clamped)
{
	float wide = cl_newradar_size->value * ScreenWidth * gHUD.m_flScale;
	float R = wide * 0.5f;

	float dx = origin[0] - gHUD.m_vecOrigin[0];
	float dy = origin[1] - gHUD.m_vecOrigin[1];

	float yaw = gHUD.m_vecAngles[1] * (M_PI / 180.0f);
	float yawSin = sinf(yaw), yawCos = cosf(yaw);

	float x = dx * yawSin - dy * yawCos;
	float y = dx * (-yawCos) - dy * yawSin;

	// zoom 必须和地图瓦片绘制用的是同一份（CHudSpectator 那份），否则站点会整体偏移
	float zoom = 10.0f;
	float overviewZoom = gHUD.m_Spectator.m_OverviewData.zoom;
	if (overviewZoom <= 0.0f)
		overviewZoom = m_OverviewData.zoom;
	if (overviewZoom <= 0.0f)
		overviewZoom = 4.0f;	// 没有 overview txt 时的默认缩放

	outX = (wide * 0.5f) + (x / zoom) * overviewZoom;
	outY = (wide * 0.5f) + (y / zoom) * overviewZoom;

	// 显示范围上限 = radar_north 外框半径（233/259 的圆环），站点最远只贴到外框边缘
	float diskR = R * (233.0f / 259.0f);

	// 出界不再跳过，沿射线钳到盘边 —— 以前 A/B 完全不显示就是这个 continue 造成的
	clamped = false;
	float vx = outX - wide * 0.5f;
	float vy = outY - wide * 0.5f;
	float d = sqrtf(vx * vx + vy * vy);
	if (d > diskR * 0.97f)
	{
		float k = (diskR * 0.97f) / (d > 0.001f ? d : 1.0f);
		outX = wide * 0.5f + vx * k;
		outY = wide * 0.5f + vy * k;
		clamped = true;
	}
	return !clamped;
}

void CHudRadarModern::DrawBombSites(float wide, float tall)
{
	if (gHUD.m_iBombSiteCount <= 0)
		return;

	// 尺寸照 APK 实测：A/B 字高约占雷达盘直径 7%，盘直径 0.9*wide → 0.063*wide
	float iconSize = wide * 0.063f;
	float half = iconSize * 0.5f;

	for (int i = 0; i < gHUD.m_iBombSiteCount; i++)
	{
		SharedTexture &tex = (gHUD.m_szBombSiteName[i][0] == 'B') ? m_texSiteB : m_texSiteA;
		if (!tex || !tex->valid())
			continue;

		float px = 0, py = 0;
		bool clamped = false;
		CalcSitePoint(gHUD.m_BombSiteOrigin[i], px, py, clamped);

		// APK 里贴边的 A/B 和盘内的一模一样：不缩小、不降透明度，字正立在盘边缘
		DrawRadarTex(tex, px, py, half, half, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f);
	}
}

void CHudRadarModern::DrawRadarPanelBase(float wide, float tall)
{
	// pointing_player 原图 256×256、圆盘直径 134；radar_north 外框圆环直径 233/259*wide，
	// 放大 256/134 后再按 233/259 收敛，让内盘正好贴住外框内径。
	if (m_texPointingPlayer && m_texPointingPlayer->valid())
	{
		float scale = (256.0f / 134.0f) * (233.0f / 259.0f);
		float half = (wide * 0.5f) * scale;

		DrawRadarTex(m_texPointingPlayer, wide * 0.5f, tall * 0.5f, half, half, 0.0f, 1.0f, 1.0f, 1.0f, 0.9f);
	}
}

void CHudRadarModern::DrawRadarNorth(float wide, float tall)
{
	// radar_north 是整圈外框 + 顶部 N：和 pointing_player 同尺寸、同中心，
	// 绕盘心转 -yaw，N 就永远停在北方位置（圆环本身对称，视觉上就是 N 沿环滑动指向北）
	if (!m_texRadarNorth || !m_texRadarNorth->valid())
		return;

	float cx = wide * 0.5f, cy = tall * 0.5f;
	float half = wide * 0.5f;

	// CF 风格：指北针不跟屏幕硬同步 —— 临界阻尼弹簧跟随，转向时明显滞后，停手后慢慢追到北方
	float targetYaw = gHUD.m_vecAngles[1];
	float delta = targetYaw - m_flNorthAngle;
	while (delta > 180.0f)  delta -= 360.0f;
	while (delta < -180.0f) delta += 360.0f;

	float dt = gHUD.m_flTime - m_flLastNorthTime;
	if (dt <= 0.0f || dt > 0.2f)	// 首帧 / 卡顿保护
		dt = 0.016f;
	m_flLastNorthTime = gHUD.m_flTime;

	const float omega = 7.0f;	// 7 rad/s ≈ 0.29s 时间常数，看得出惯性但不脱节
	float accel = omega * omega * delta - 2.0f * omega * m_flNorthVel;
	m_flNorthVel += accel * dt;
	if (m_flNorthVel >  900.0f) m_flNorthVel =  900.0f;
	if (m_flNorthVel < -900.0f) m_flNorthVel = -900.0f;

	m_flNorthAngle += m_flNorthVel * dt;
	if (m_flNorthAngle > 180.0f)  m_flNorthAngle -= 360.0f;
	if (m_flNorthAngle < -180.0f) m_flNorthAngle += 360.0f;

	float northYaw = m_flNorthAngle * (M_PI / 180.0f);

	DrawRadarTex(m_texRadarNorth, cx, cy, half, half, -northYaw, 1.0f, 1.0f, 1.0f, 1.0f);
}

void CHudRadarModern::InitHUDData()
{
	Reset();
}

void CHudRadarModern::BuildHostageList(void)
{
	int index = 1;

	for (int i = 1; ; i++)
	{
		cl_entity_t *entity = gEngfuncs.GetEntityByIndex(i);

		if (!entity)
			break;

		model_t *model = entity->model;

		if (model)
		{
			if (model->name[0] == '*')
				continue;

			if (!strcmp(model->name, "models/hostage.mdl"))
			{
				m_pHostages[index] = entity;
				index++;
			}
		}
	}

	for (int i = index; i <= MAX_HOSTAGES; i++)
		m_pHostages[i] = NULL;
}

bool CHudRadarModern::IsValidEntity(cl_entity_s *pEntity)
{
	if (pEntity && pEntity->model && pEntity->model->name[0] && !(pEntity->curstate.messagenum < gEngfuncs.GetLocalPlayer()->curstate.messagenum))
		return true;

	return false;
}

#ifdef _MSC_VER
#pragma optimize("", off)
#endif

bool CHudRadarModern::CalcPoint(float *origin, int &screenX, int &screenY, int &scale)
{
	int wide, tall;
	tall = wide = cl_newradar_size->value * ScreenWidth * gHUD.m_flScale;

	float dx = origin[0] - gHUD.m_vecOrigin[0];
	float dy = origin[1] - gHUD.m_vecOrigin[1];

	float yaw = gHUD.m_vecAngles[1] * (M_PI / 180.0);

	float yawSin = sin(yaw);
	float yawCos = cos(yaw);

	float x = dx * yawSin - dy * yawCos;
	float y = dx * (-yawCos) - dy * yawSin;

	float zoom = 10;
	bool scaled = false;

	// 没有地图 txt 时 zoom 是 0，会把所有标记压到圆心；给个可用默认值
	float overviewZoom = m_OverviewData.zoom > 0.0f ? m_OverviewData.zoom : 4.0f;

	screenX = (wide / 2) + (x / zoom) * overviewZoom;
	screenY = (tall / 2) + (y / zoom) * overviewZoom;

	bool result = false;
	float scalleRate = (1 / 1.2);

	if (screenX < 0 + scale)
	{
		screenX = 0;
		result = true;
		scale *= scalleRate;
		scaled = true;
		screenX += scale + 1;
	}
	else if (screenX >= wide - scale)
	{
		screenX = wide;
		result = true;
		scale *= scalleRate;
		scaled = true;
		screenX -= scale + 1;
	}

	if (screenY < 0 + scale)
	{
		screenY = 0;
		result = true;

		if (!scaled)
			scale *= scalleRate;

		screenY += scale + 1;
	}
	else if (screenY >= tall - scale)
	{
		screenY = wide;
		result = true;

		if (!scaled)
			scale *= scalleRate;

		screenY -= scale + 1;
	}

	return result;
}

#ifdef _MSC_VER
#pragma optimize("", on)
#endif

void CHudRadarModern::DrawSprite(int x, int y, HSPRITE hspr, float yaw, int scale, int r, int g, int b, int a)
{
	if (hspr == 0)
	{
		gEngfuncs.pfnFillRGBA(x - 10, y - 10, 20, 20, r, g, b, a);
		return;
	}

	int wide, tall;
	tall = wide = cl_newradar_size->value * ScreenWidth * gHUD.m_flScale;
	if (x < 0 || x > wide || y < 0 || y > tall)
		return;

	gEngfuncs.pTriAPI->CullFace(TRI_NONE);
	gEngfuncs.pTriAPI->Color4ub(r, g, b, a);

	struct model_s *model = (struct model_s *)gEngfuncs.GetSpritePointer(hspr);
	gEngfuncs.pTriAPI->SpriteTexture(model, 0);

	vec3_t forward, right, sub;
	sub[0] = sub[2] = 0;
	sub[1] = yaw - 90.0;

	gEngfuncs.pfnAngleVectors(sub, forward, right, NULL);

	gEngfuncs.pTriAPI->Begin(TRI_QUADS);
	gEngfuncs.pTriAPI->TexCoord2f(1, 0);
	gEngfuncs.pTriAPI->Vertex3f(x + right.x * scale + forward.x * scale, y + right.y * scale + forward.y * scale, 0);
	gEngfuncs.pTriAPI->TexCoord2f(0, 0);
	gEngfuncs.pTriAPI->Vertex3f(x + right.x * scale + forward.x * -scale, y + right.y * scale + forward.y * -scale, 0);
	gEngfuncs.pTriAPI->TexCoord2f(0, 1);
	gEngfuncs.pTriAPI->Vertex3f(x + right.x * -scale + forward.x * -scale, y + right.y * -scale + forward.y * -scale, 0);
	gEngfuncs.pTriAPI->TexCoord2f(1, 1);
	gEngfuncs.pTriAPI->Vertex3f(x + right.x * -scale + forward.x * scale, y + right.y * -scale + forward.y * scale, 0);
	gEngfuncs.pTriAPI->End();
}
