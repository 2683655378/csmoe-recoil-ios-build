/*
hud_overlays.cpp - HUD Overlays
Copyright (C) 2015-2016 a1batross

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software Foundation,
Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

In addition, as a special exception, the author gives permission to
link the code of this program with the Half-Life Game Engine ("HL
Engine") and Modified Game Libraries ("MODs") developed by Valve,
L.L.C ("Valve").  You must obey the GNU General Public License in all
respects for all of the code used other than the HL Engine and MODs
from Valve.  If you modify this file, you may extend this exception
to your version of the file, but you are not obligated to do so.  If
you do not wish to do so, delete this exception statement from your
version.

*/

#include "hud.h"
#include "triangleapi.h"
#include "r_efx.h"
#include "cl_util.h"

#include "draw_util.h"
#include "moe_cfg.h"

int CHudSniperScope::Init()
{
	gHUD.AddHudElem(this);
	m_iFlags = HUD_DRAW;
	m_iLastScopeState = -1;

	return 1;
}

int CHudSniperScope::VidInit()
{
	// 整张开镜纹理：默认 scope/awm.tga，可在 weapon_awp.txt 里用 ScopeTexture 换图
	const char *pszTex = cl::MCFG_Str("weapon_awp", "ScopeTexture", "scope/awm.tga");

	R_InitTexture(m_texScope, (char *)cl::MCFG_Path(pszTex));

	// 移动 / 空中各用一张镜图，缺文件就退回 awm.tga
	const char *pszMove = cl::MCFG_Str("weapon_awp", "ScopeTextureMove", "scope/awm_move.tga");
	const char *pszJump = cl::MCFG_Str("weapon_awp", "ScopeTextureJump", "scope/awm_jump.tga");

	{
		const char *pMove = cl::MCFG_Path(pszMove);
		const char *pJump = cl::MCFG_Path(pszJump);

		R_InitTexture(m_texScopeMove, (char *)pMove);
		R_InitTexture(m_texScopeJump, (char *)pJump);

		gEngfuncs.Con_Printf("AWP scope move: %s -> %s %dx%d\n", pszMove, pMove,
			m_texScopeMove ? m_texScopeMove->w() : 0, m_texScopeMove ? m_texScopeMove->h() : 0);
		gEngfuncs.Con_Printf("AWP scope jump: %s -> %s %dx%d\n", pszJump, pJump,
			m_texScopeJump ? m_texScopeJump->w() : 0, m_texScopeJump ? m_texScopeJump->h() : 0);
	}

	if (m_texScope && m_texScope->valid())
		gEngfuncs.Con_Printf("AWP scope: tex=%s %dx%d screen=%dx%d true=%dx%d\n",
			pszTex, m_texScope->w(), m_texScope->h(), ScreenWidth, ScreenHeight, TrueWidth, TrueHeight);
	else
		gEngfuncs.Con_Printf("AWP scope: load failed %s\n", pszTex);

	left = (TrueWidth - TrueHeight)/2;
	right = left + TrueHeight;
	centerx = TrueWidth/2;
	centery = TrueHeight/2;
	return 1;
}

// 用同一张镜图的黑色边缘像素直接铺满镜图之外的区域（自定义 uv 的四边形），
// 不再依赖 FillRGBABlend，免得某些设备和画布对不上时左边黑、右边透
static void ScopeDrawQuadUV(float x1, float y1, float x2, float y2,
	float u1, float v1, float u2, float v2)
{
	gEngfuncs.pTriAPI->Begin(TRI_QUADS);
	gEngfuncs.pTriAPI->TexCoord2f(u1, v1); gEngfuncs.pTriAPI->Vertex3f(x1, y1, 0);
	gEngfuncs.pTriAPI->TexCoord2f(u1, v2); gEngfuncs.pTriAPI->Vertex3f(x1, y2, 0);
	gEngfuncs.pTriAPI->TexCoord2f(u2, v2); gEngfuncs.pTriAPI->Vertex3f(x2, y2, 0);
	gEngfuncs.pTriAPI->TexCoord2f(u2, v1); gEngfuncs.pTriAPI->Vertex3f(x2, y1, 0);
	gEngfuncs.pTriAPI->End();
}

int CHudSniperScope::Draw(float flTime)
{
	// 只在真正进入狙击镜倍率（<=40）时画；收缩感交给世界视野（FOV）过渡，镜图本身不缩放
	if (gHUD.m_iFOV <= 0 || gHUD.m_iFOV > 40)
		return 1;

	// 按状态挑镜图：空中 -> awm_jump，移动 -> awm_move，其余 -> awm
	// 速度用 HUD 里 origin 差分出来的真实值（curstate.velocity 对本地玩家经常是 0）
	cl_entity_t *pLocal = gEngfuncs.GetLocalPlayer();
	float flSpeed2D = gHUD.m_flMoveSpeed;
	float flFall = gHUD.m_flFallSpeed;
	bool bOnGround = true;

	if (pLocal && pLocal->curstate.onground != -1)
		bOnGround = true;
	else if (pLocal)
		bOnGround = false;

	// 竖直方向明显在动，也按空中处理（跳起/下落）
	if (fabsf(flFall) > 40.0f)
		bOnGround = false;

	UniqueTexture *pTex = &m_texScope;

	if (!bOnGround && m_texScopeJump && m_texScopeJump->valid())
		pTex = &m_texScopeJump;
	else if (bOnGround && flSpeed2D > 10.0f && m_texScopeMove && m_texScopeMove->valid())
		pTex = &m_texScopeMove;

	// 屏上读数：ScopeDebug 非 0 时在左上角显示状态与纹理尺寸
	if (cl::MCFG_Int("weapon_awp", "ScopeDebug", 0) != 0)
	{
		char szDbg[256];
		snprintf(szDbg, sizeof(szDbg), "scope:%s spd:%.0f vz:%.0f gnd:%d m:%dx%d j:%dx%d",
			pTex == &m_texScopeJump ? "jump" : (pTex == &m_texScopeMove ? "move" : "normal"),
			flSpeed2D, flFall, bOnGround ? 1 : 0,
			(m_texScopeMove && m_texScopeMove->valid()) ? m_texScopeMove->w() : 0,
			(m_texScopeMove && m_texScopeMove->valid()) ? m_texScopeMove->h() : 0,
			(m_texScopeJump && m_texScopeJump->valid()) ? m_texScopeJump->w() : 0,
			(m_texScopeJump && m_texScopeJump->valid()) ? m_texScopeJump->h() : 0);

		DrawUtils::DrawHudString(12, 12, 1200, szDbg, 255, 255, 0);
	}

	// 状态切换时打一条日志，方便确认到底选了哪张图
	{
		int iState = 0;

		if (pTex == &m_texScopeJump)
			iState = 2;
		else if (pTex == &m_texScopeMove)
			iState = 1;

		if (iState != m_iLastScopeState)
		{
			m_iLastScopeState = iState;
			gEngfuncs.Con_Printf("AWP scope state: %s (speed=%.0f onground=%d)\n",
				iState == 2 ? "jump" : (iState == 1 ? "move" : "normal"), flSpeed2D, bOnGround ? 1 : 0);
		}
	}

	// 当前这张没纹理就什么都不画：不再回退到原版四块 arc + 十字线
	if (!(*pTex) || !(*pTex)->valid())
		return 1;

	// 用引擎当前真实的渲染尺寸来算（不要用 cvar 推出来的 TrueWidth，
	// 部分设备上和实际画布对不上，会导致黑边只盖住一部分屏幕）
	SCREENINFO si = {};
	gEngfuncs.pfnGetScreenInfo(&si);
	float flSW = si.iWidth > 0 ? (float)si.iWidth : (float)TrueWidth;
	float flSH = si.iHeight > 0 ? (float)si.iHeight : (float)TrueHeight;
	if (flSW <= 0 || flSH <= 0)
		return 1;

	float flAspect = cl::MCFG_Float("weapon_awp", "ScopeAspect", 1.7778f);
	if (flAspect < 0.4f) flAspect = 0.4f;
	if (flAspect > 4.0f) flAspect = 4.0f;

	// 高度铺满，按宽高比算宽度；太宽就改成宽度铺满（不裁、不压扁）
	float flW = flSH * flAspect;
	float flH = flSH;
	if (flW > flSW)
	{
		flW = flSW;
		flH = flW / flAspect;
	}
	float flX = (flSW - flW) * 0.5f;
	float flY = (flSH - flH) * 0.5f;
	left = flX;
	right = flX + flW;

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
	gEngfuncs.pTriAPI->Brightness(1.0);
	gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
	gEngfuncs.pTriAPI->CullFace(TRI_NONE);

	(*pTex)->Bind();

	// 镜图之外（左右宽屏多出来的那两条）默认不补黑，留透明露出画面。
	// 想要黑边就在 txt 里把 ScopeLetterbox 写成 1
	if (cl::MCFG_Int("weapon_awp", "ScopeLetterbox", 0) != 0)
	{
		const float B = 0.0015f;	// 取镜图最外圈那一列/一行
		if (flX > 0)
			ScopeDrawQuadUV(0, 0, flX, flSH, B, 0.0f, B, 1.0f);
		if (flX + flW < flSW)
			ScopeDrawQuadUV(flX + flW, 0, flSW, flSH, 1.0f - B, 0.0f, 1.0f - B, 1.0f);
		if (flY > 0)
			ScopeDrawQuadUV(0, 0, flSW, flY, 0.0f, B, 1.0f, B);
		if (flY + flH < flSH)
			ScopeDrawQuadUV(0, flY + flH, flSW, flSH, 0.0f, 1.0f - B, 1.0f, 1.0f - B);
	}

	// 整张镜图
	ScopeDrawQuadUV(flX, flY, flX + flW, flY + flH, 0.0f, 0.0f, 1.0f, 1.0f);

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);

	return 0;
}

void CHudSniperScope::Shutdown()
{
	m_texScope.reset();
	m_texScopeMove.reset();
	m_texScopeJump.reset();
}
