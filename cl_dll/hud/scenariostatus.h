
#pragma once

class CHudScenarioStatus : public CHudBase
{
public:
	int Init(void);
	int VidInit(void);
	void Reset(void);
	int Draw(float fTime);

public:
	int MsgFunc_Scenario(const char *pszName, int iSize, void *pbuf);

public:
	HSPRITE m_hSprite;
	wrect_t m_rect;
	UniqueTexture m_pTexture_Black;
	SharedTexture m_texC4Danger;		// gfx/vgui/c4danger.tga
	SharedTexture m_texC4DangerBg;		// gfx/vgui/c4danger_bg.tga
	int m_alpha;
	float m_nextFlash;
	float m_flashInterval;
	int m_flashAlpha;
	int m_iRepeatTimes;
	bool m_bBombTicking;		// 本次 Scenario 消息是否来自 C4 安放后的 bombticking
	float m_flC4Flash;			// 最近一次 C4 beep 的时间
	int m_iC4FlashCount;		// 该次 beep 要闪几下（beep1→1 下 … beep5→5 下）
};