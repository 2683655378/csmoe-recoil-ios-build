#pragma once

// CF 风格右下角枪显：用 gfx/vgui/weaponlist/weapon_<类名>.tga 画当前手持武器剪影
// 开启 android_hud 时替代旧 spr 武器选择列表
class CHudWeaponIcon : public CHudBase
{
public:
	int Init(void);
	int VidInit(void);
	void Reset(void);
	void Think(void);
	int Draw(float fTime);

private:
	bool  LoadForWeapon(const char *name);

	int   m_iCurId;
	char  m_szCur[128];
	char  m_szDisplay[128];
	float m_flShowAt;	// 进场起始时间（旧淡入，保留兼容）
	// ===== 出场/消失状态机（逆向 CHudAmmo::DrawWpnList）=====
	// 0 入场 0.25s（alpha→255、X→-30·vb）  1 停留 0.40s  2 淡出 0.40s（alpha→0、X→0）  3 消失
	int   m_iAnimState;
	float m_flStateAt;	// 当前状态开始时间
	float m_flAnimA;	// 跟随中的 alpha（0~255）
	float m_flAnimX;	// 跟随中的横向偏移（vb）
	float m_flAnimLast;	// 上一帧时间（求 dt）
	// 上一把枪的残影：切枪时先设“淡出”，新枪从左侧入场，两者交叉
	bool  m_bGhost;
	float m_flGhostA;
	float m_flGhostX;
	SharedTexture m_texGhost;
	float m_flIconRetry;
	float m_flFontRetry;	// 字体纹理失效后的重试计时（换图/重开房间会 flush 纹理）
	float m_flLastAmmo;		// 占位：换弹时轻微闪烁（可留空）

	// 枪显点亮（RGB）
	float m_flHeat;		// 主武器持续开火热度 0~1：绿 -> 黄 -> 红
	float m_flGlowUntil;	// 副武器/投掷物的绿灯闪一下的截止时间
	float m_flLastTime;		// 上一帧时间，用来算热度变化
	int   m_iLastLive;		// 上一帧的弹数（弹夹+携带）；掉了 = 打出一枪/扔出一颗
	float m_flLastShotAt;	// 最后一发实际打出去的时间（判断连发有没有断）
	int   m_iBurst;			// 这一串连发已经打掉多少发
	int   m_iMaxClip;		// 这把枪的弹夹容量（按它算颜色档位）
	float m_flPulse;		// 每打一枪的「闪一下」强度，0.1 秒衰减到 0
	int   m_iDrawId;		// Draw 里上一帧记下的武器（切枪判定用，避免误闪）
	char  m_szDraw[128];
	SharedTexture m_texIcon;
	float m_flBBoxL, m_flBBoxR;	// 剪影在 tga 画布里的左右边界（0~1），用于把名字对准枪身
	float m_flBBoxT, m_flBBoxB;	// 剪影在 tga 画布里的上下边界（0~1），用于贴面板/贴名字
	SharedTexture m_texFont;	// gfx/vgui/weaponlist/font.tga 位图字体（10列×4行，字符集 A-Z0-9-_.)

	// 控制台可调：cl_wix 右边距 / cl_wiy 垂直偏移 / cl_wifont 名字字号
	struct cvar_s *m_pFont;	// cl_wi_font 名字字号倍率
	struct cvar_s *m_pRate;	// cl_wi_rgb_rate 剪影点亮/褪色速度（每秒，默认 2.5）
};
