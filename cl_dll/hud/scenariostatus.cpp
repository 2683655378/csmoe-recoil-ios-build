#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "cl_util.h"
#include "vgui_parser.h"
#include "draw_util.h"
#include "triangleapi.h"
DECLARE_MESSAGE(m_scenarioStatus, Scenario)

int CHudScenarioStatus::Init(void)
{
	HOOK_MESSAGE(Scenario);

	m_iFlags = 0;

	gHUD.AddHudElem(this);
	return 1;
}

int CHudScenarioStatus::VidInit(void)
{
	m_alpha = 100;
	m_hSprite = 0;
	R_InitTexture(m_pTexture_Black, "resource/hud/csgo/black");
	R_InitTexture(m_texC4Danger, "gfx/vgui/c4danger");
	R_InitTexture(m_texC4DangerBg, "gfx/vgui/c4danger_bg");
	m_iRepeatTimes = 0;
	m_bBombTicking = false;
	m_flC4Flash = -10.0f;
	m_iC4FlashCount = 1;
	return 1;
}

void CHudScenarioStatus::Reset(void)
{
	m_iFlags &= ~HUD_ACTIVE;
	m_hSprite = 0;
	m_iRepeatTimes = 0;
	m_nextFlash = 0;
	m_bBombTicking = false;
	m_flC4Flash = -10.0f;
	m_iC4FlashCount = 1;
}

int CHudScenarioStatus::Draw(float fTime)
{
	if ((gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH) || g_iUser1)
		return 1;

	if (gEngfuncs.IsSpectateOnly())
		return 1;

	if (!m_hSprite)
		return 1;

	if (m_iFlags & HUD_ACTIVE)
	{
		int r, g, b;
		// 新 HUD（hud_csgo 或 android_hud 任一开启）：C4 提示一律改用 gfx/vgui 的 tga 面板，
		// 不再画 1.6 的 bombticking 精灵
		bool bNewHud = ( gHUD.m_csgohud->value || gHUD.m_androidhud->value );
		if (bNewHud && m_bBombTicking)
		{
			// 闪烁严格按 c4_beep1~5.wav 的实测节奏走（数过每个音效里的"滴"数）：
			//   beep1 → 1 响（0.68s 处）        beep2 → 2 响（间隔 0.74s）
			//   beep3 → 3 响（间隔 0.50s）      beep4 → 5 响（间隔 0.29s）
			//   beep5 → 8 响（间隔 0.19s）
			// 每响持续 0.132s（音效里单滴的包络长度），线性淡出；c4danger.tga 本身常亮不闪
			static const int   C4_BLINK_COUNT[5] = { 1, 2, 3, 5, 8 };
			static const float C4_BLINK_START[5] = { 0.68f, 0.29f, 0.15f, 0.10f, 0.02f };
			static const float C4_BLINK_GAP[5]   = { 0.00f, 0.74f, 0.50f, 0.29f, 0.19f };
			const float BLINK_LEN = 0.132f;

			int iIdx = m_iC4FlashCount - 1;
			if( iIdx < 0 ) iIdx = 0;
			if( iIdx > 4 ) iIdx = 4;

			int iBlinks = C4_BLINK_COUNT[iIdx];
			float fStart = C4_BLINK_START[iIdx];
			float fGap = C4_BLINK_GAP[iIdx];

			float ft = gHUD.m_flTime - m_flC4Flash - fStart;
			float flashA = 0.0f;
			if( ft >= 0.0f && ft < fGap * (float)( iBlinks - 1 ) + BLINK_LEN )
			{
				float phase = ( iBlinks <= 1 ) ? ft : fmodf( ft, fGap );
				if( phase < BLINK_LEN )
					flashA = 1.0f - phase / BLINK_LEN;
			}

			// 穿越火线风格配色：越到后面越激进，亮起瞬间偏白再落回本色
			static const int C4_BLINK_RGB[5][3] =
			{
				{ 255, 235, 130 },		// beep1：淡黄白（刚安包，危险感还没起来）
				{ 255, 205, 60 },		// beep2：亮黄
				{ 255, 165, 40 },		// beep3：橙
				{ 255, 105, 30 },		// beep4：橙红
				{ 255, 45, 35 }			// beep5：正红（即将爆炸）
			};
			int cr = C4_BLINK_RGB[iIdx][0];
			int cg = C4_BLINK_RGB[iIdx][1];
			int cb = C4_BLINK_RGB[iIdx][2];

			float fWhite = flashA * 0.60f;			// 闪光峰值往白里提，衰减回落本色
			int fr = (int)( cr + ( 255 - cr ) * fWhite );
			int fg = (int)( cg + ( 255 - cg ) * fWhite );
			int fb = (int)( cb + ( 255 - cb ) * fWhite );
			(void)fr; (void)fg; (void)fb;

			float pw = 69.0f;							// c4danger.tga 165×144，固定 69px 宽
			float ph = pw * (144.0f / 165.0f);
			float px = (ScreenWidth - pw) * 0.5f;
			float py = ScreenHeight * 0.105f;

			gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);

			// 底衬：c4danger_bg 是纯白遮罩，需染色；按 1.875 倍与面板同心叠放
			if (m_texC4DangerBg && m_texC4DangerBg->valid())
			{
				float bw = pw * 1.0f;				// 与面板同尺寸
				float bh = ph * 1.0f;
				float bx = px - (bw - pw) * 0.5f;
				float by = py - (bh - ph) * 0.5f;
				gEngfuncs.pTriAPI->Color4ub(fr, fg, fb, (int)(210.0f * flashA));
				m_texC4DangerBg->Bind();
				DrawUtils::Draw2DQuadScaled(bx, by, bx + bw, by + bh);
			}

			if (m_texC4Danger && m_texC4Danger->valid())
			{
				gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
				m_texC4Danger->Bind();
				DrawUtils::Draw2DQuadScaled(px, py, px + pw, py + ph);
			}

			gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
		}
		else 
		{
			DrawUtils::UnpackRGB(r, g, b, RGB_YELLOWISH);

			int x = gHUD.m_Timer.m_closestRight;
			int y = ScreenHeight + (3 * gHUD.m_iFontHeight) / -2 - (m_rect.bottom - m_rect.top - gHUD.m_iFontHeight) / 2;
			int w = m_rect.right - m_rect.left;

			DrawUtils::ScaleColors(r, g, b, m_alpha);

			if (m_alpha > 100)
				m_alpha *= 0.9;

			for (int i = 0; i < m_iRepeatTimes; ++i)
			{
				SPR_Set(m_hSprite, r, g, b);
				SPR_DrawAdditive(0, x, y, &m_rect);
				x += w;
			}
		}
	}

	if (m_flashInterval && fTime >= m_nextFlash)
	{
		m_nextFlash = m_flashInterval + fTime;
		m_alpha = m_flashAlpha;
	}

	return 1;
}

int CHudScenarioStatus::MsgFunc_Scenario(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);

	bool wasActive = m_iFlags & HUD_ACTIVE;
	const char *spriteName;
	int sprIndex;
	int alpha;

	if (!reader.ReadByte())
	{
		m_iFlags &= ~HUD_ACTIVE;
		m_bBombTicking = false;
		return 1;
	}

	m_iFlags |= HUD_ACTIVE;

	spriteName = reader.ReadString();
	m_bBombTicking = ( !stricmp( spriteName, "bombticking" ) || !stricmp( spriteName, "bombticking1" ) );
	if (sscanf(spriteName, "hostage%d", &m_iRepeatTimes) == 1)
	{
		spriteName = "hostage";
	}
	else
	{
		m_iRepeatTimes = 1;
	}
	sprIndex = gHUD.GetSpriteIndex(spriteName);

	m_hSprite = gHUD.GetSprite(sprIndex);
	m_rect = gHUD.GetSpriteRect(sprIndex);

	alpha = reader.ReadByte();

	if (alpha < MIN_ALPHA)
		alpha = MIN_ALPHA;

	m_flashAlpha = alpha;

	if (wasActive)
		alpha = m_alpha;
	else
		m_alpha = alpha;

	if (alpha == MIN_ALPHA)
		return 1;

	int iRawInterval = reader.ReadShort();

	// 服务端每次 beep 会把当前档位（1~5）写进 interval 字段：
	// 1~5 对应 beep1~beep5，闪对应次数；>=20 是旧的稀疏闪烁消息，不触发闪
	if( iRawInterval >= 1 && iRawInterval <= 5 )
	{
		m_iC4FlashCount = iRawInterval;
		m_flC4Flash = gHUD.m_flTime;
	}

	m_flashInterval = iRawInterval * 0.01;

	if (!m_nextFlash)
		m_nextFlash = gHUD.m_flTime;

	m_nextFlash += reader.ReadShort() * 0.01;
	return 1;
}
