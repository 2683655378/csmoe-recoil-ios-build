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
//  hud_update.cpp
//

#include <math.h>
#include "hud.h"
#include "cl_util.h"
#include <stdlib.h>
#include <memory.h>

int CL_ButtonBits( int );
void CL_ResetButtonBits( int bits );

extern float v_idlescale;
extern void HUD_SetCmdBits( int bits );

int CHud::UpdateClientData(client_data_t *cdata, float time)
{
	m_vecOrigin = cdata->origin;

	// origin 差分求速度（做一点平滑，避免预测抖动）
	{
		if (m_flPrevOriginTime > 0.0f && time > m_flPrevOriginTime)
		{
			const float dt = time - m_flPrevOriginTime;
			const float dx = cdata->origin[0] - m_vecPrevOrigin[0];
			const float dy = cdata->origin[1] - m_vecPrevOrigin[1];
			const float dz = cdata->origin[2] - m_vecPrevOrigin[2];
			const float flHard = sqrt(dx * dx + dy * dy) / dt;

			m_flMoveSpeed = m_flMoveSpeed * 0.6f + flHard * 0.4f;
			m_flFallSpeed = m_flFallSpeed * 0.6f + (dz / dt) * 0.4f;
		}

		m_vecPrevOrigin = cdata->origin;
		m_flPrevOriginTime = time;
	}
	m_vecAngles = cdata->viewangles;

	m_iKeyBits = CL_ButtonBits( 0 );
	m_iWeaponBits = cdata->iWeaponBits;

	Think();

	// 世界视野缓动：把整数倍率插值成浮点 FOV 交给引擎，画面才是"被拉动"的
	if (m_bFOVAnimating)
	{
		if (m_bFOVAnimPending)
		{
			m_flFOVAnimStart = time;
			m_bFOVAnimPending = false;
		}

		const float flTotal = m_flFOVAnimTime > 0.0f ? m_flFOVAnimTime : 0.0f;
		float t = 1.0f;

		if (flTotal > 0.0f)
			t = (time - m_flFOVAnimStart) / flTotal;

		if (t >= 1.0f)
		{
			m_flFOVRender = m_flFOVAnimTo;
			m_bFOVAnimating = false;
		}
		else
		{
			if (t < 0.0f)
				t = 0.0f;

			// 缓出：起手快、尾段慢慢贴合，收缩/拉开都有"惯性"
			const float e = 1.0f - (1.0f - t) * (1.0f - t);

			m_flFOVRender = m_flFOVAnimFrom + (m_flFOVAnimTo - m_flFOVAnimFrom) * e;
		}
	}
	else
	{
		m_flFOVRender = (float)m_iFOV;
	}

	cdata->fov = m_flFOVRender > 1.0f ? m_flFOVRender : (float)m_iFOV;
	
	v_idlescale = m_iConcussionEffect;

	CL_ResetButtonBits( m_iKeyBits );

	// return 1 if in anything in the client_data struct has been changed, 0 otherwise
	return 1;
}


