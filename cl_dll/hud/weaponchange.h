#pragma once

// r_texture.h 里的内联实现要用到 cl_dll.h 里的 gRenderAPI / g_iXash，先把它带上
#include "cl_dll.h"
#include "r_texture.h"

//
// CF 风格「右侧武器列表」：按 Q（lastinv）时把身上所有武器竖排列出来
//
//   ┌──────────────────────────────────┐
//   │ 主武器   CHANGE_WPN_BG + weapon_ak47.tga      │  ← 基础武器统一用普通底板
//   │ 副武器   CHANGE_WPN_BG + weapon_deagle.tga    │
//   │ 近战     CHANGE_WPN_BG + weapon_knife.tga     │
//   │ 投掷物   CHANGE_WPN_BG + weapon_hegrenade.tga │
//   │ C4       CHANGE_WPN_BG + weapon_c4.tga        │
//   └──────────────────────────────────┘
//   CHANGE_WPN_H_BG（金色"快速切换"）只给英雄武器用，默认不加载。
//
// 行顺序就是 CS 的槽位顺序：主武器(0) → 副武器(1) → 近战(2) → 投掷物(3) → C4(4)，
// 投掷物三颗共用一行（优先当前手持/要切过去的那颗），C4 单独一行。
// 武器列表来自客户端 gWR（由服务端下发的 weapons 位掩码同步），所以只显示"身上有的"武器。
//
// 控制台：
//     cl_wpnchange       0/1/2  0=关，1=只在按 Q 时弹（默认），2=任何换枪都弹
//     cl_wpnchange_hl    0/1    英雄武器才用的金色「快速切换」底板（默认 0，基础武器不加载）
//     cl_wpnchange_time  1.0    滑出后停留多久才开始回位/淡出（秒）
//     cl_wpnchange_fade  0.16   淡出时长（秒，默认和后滑等长）
//     cl_wpnchange_scale 1.0    整体大小倍率
//     cl_wpnchange_x     10     距屏幕右边缘（HUD 虚拟像素）
//     cl_wpnchange_y     0.55   列表整体中心在屏幕高度的比例
//
// 出场/消失按参考视频：按下 Q 同一帧瞬间出现（整块不滑入/不淡入），所有行在原点；
// 0.30s smoothstep 展开：没切到的行向右后滑 0.10 行宽，切到的那行向左滑出 0.16 行宽；
// 开始淡出的同时：所有行一起滑回原点（0.16s），和淡出一起进行。
//
class CHudWeaponChange : public CHudBase
{
public:
	enum { MAX_ROWS = 12, MAX_SLOT_ROWS = 8 };

	int Init(void);
	int VidInit(void);
	void Reset(void);
	void InitHUDData(void);
	void Think(void);
	int Draw(float fTime);

	// lastinv / cf_qswitch 命令调用：弹一次右侧武器列表
	void TriggerQuickSwitch(void);

private:
	enum panel_type_e
	{
		PANEL_Q = 1,		// 按 Q 的快速切换（高亮要切过去的那把）
		PANEL_NORMAL = 2,	// 普通换枪（高亮当前这把）
	};

	bool LoadBackgrounds(void);
	bool LoadRowTexture(int row, const char *name);
	void BuildRows(void);
	void StartPanel(int type, const char *weapon);
	void StopPanel(void);
	bool IsEnabled(void) const;
	int  GetMode(void) const;

	SharedTexture m_texBg;		// CHANGE_WPN_BG
	SharedTexture m_texRow[MAX_ROWS];		// 每一行的枪身剪影
	char  m_szRowTex[MAX_ROWS][128];		// 每一行当前加载的武器名
	char  m_szRowPath[MAX_ROWS][160];		// 实际命中的贴图路径（调试用）
	char  m_szBgPath[160];					// CHANGE_WPN_BG 实际路径
	float m_flRowRetry[MAX_ROWS];			// 每一行纹理失效后的重试时间
	float m_flRowSlide[MAX_ROWS];			// 当前行的水平偏移（HUD 像素，负数=左）
	float m_flSlideFrom[MAX_ROWS];			// 本次缓动的起点
	float m_flSlideTo[MAX_ROWS];			// 本次缓动的终点
	float m_flSlideStart[MAX_ROWS];			// 本次缓动的开始时间

	WEAPON *m_rows[MAX_ROWS];	// 当前要显示的武器（按槽位排序，nullptr = 该槽位空着，只画底板）
	int    m_iRowSlot[MAX_ROWS];	// 每一行对应的槽位号
	bool   m_bSlotSeen[MAX_SLOT_ROWS];	// 这条命里出现过的槽位：丢光武器后仍保留那一行底板
	int    m_iRowCount;

	char  m_szWant[128];	// 要高亮的那把（Q 的预测目标 / 新切到的武器）
	char  m_szCur[128];		// 当前手持武器
	char  m_szPrev[128];	// 上一把武器：按 Q 的瞬间服务端还没回包，用它预测目标
	int   m_iCurId;			// 当前武器 id（和 m_szCur 一起判定换枪）
	int   m_iType;			// PANEL_Q / PANEL_NORMAL
	bool  m_bActive;		// 列表正在显示
	bool  m_bSeenWeapon;	// 是否已经见过第一把武器（出生/换图的那次不弹）
	float m_flStart;		// 面板动画开始时间
	float m_flBgRetryAt;	// 底板纹理失效后的下一次重载时间（换图会 flush 纹理）

	cvar_t *m_pMode;		// cl_wpnchange
	cvar_t *m_pTime;		// cl_wpnchange_time
	cvar_t *m_pFade;		// cl_wpnchange_fade
	cvar_t *m_pScale;		// cl_wpnchange_scale
	cvar_t *m_pNumKey;		// cl_wpnchange_num（数字键换枪也弹，默认 1）
	cvar_t *m_pDbg;			// cl_wpnchange_dbg（面板上打贴图路径）

	// 拾取检测：上一次武器表里出现过的 iId
	int m_iKnownId[16];
	char m_szKnownName[16][128];	// 同 id 会因为开镜换模型变化，名字才是"是不是同一把"的依据
	int m_iKnownCount;
	cvar_t *m_pX;			// cl_wpnchange_x
	cvar_t *m_pY;			// cl_wpnchange_y
};
