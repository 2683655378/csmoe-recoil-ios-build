/*
weaponchange.cpp - CF 风格右侧武器列表

按 Q（lastinv）时把身上所有武器竖排列在屏幕右侧：
    基础武器：gfx/vgui/weaponlist/CHANGE_WPN_BG.tga   + weapon_<类名>.tga
    英雄武器：gfx/vgui/weaponlist/CHANGE_WPN_H_BG.tga + weapon_<类名>.tga（金色边框 + "快速切换"）
              默认不加载、不显示；把 cl_wpnchange_hl 设为 1 才会用到 H_BG。
行顺序 = CS 槽位顺序：主武器 -> 副武器 -> 近战 -> 投掷物 -> C4，投掷物三颗共用一行。

武器列表来源：
    gWR（WeaponsResource）的 rgSlots，由 CHudAmmo::Think 用服务端下发的
    weapons 位掩码（gHUD.m_iWeaponBits）同步，所以只列"身上真的有的"武器。

两个实现上的坑：
  1) Q 键走的是服务端命令 lastinv。客户端一注册同名命令，引擎就不再自动转发给服务端，
     所以这里必须手动 pfnServerCmd("lastinv") 一次，否则按 Q 只会弹列表、不切枪。
  2) 按 Q 的瞬间服务端还没回 CurWeapon，客户端不知道最终切到哪把枪。
     这里记「上一把武器」做预测，等 CurWeapon 回来后再按真实武器刷新高亮行。
*/

#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "triangleapi.h"
#include "r_texture.h"
#include "ammohistory.h"

#include <string.h>
#include <stdio.h>

// 纹理是否真的还能用：换图时引擎会把 GL 纹理槽整体释放，
// 旧的 texnum 不会变 0，但槽里的宽高会被清掉，此时 bind 上去就是黑块
// 英雄武器开关：目前源码里全是基础武器，所以 H_BG 不加载、不显示。
// 以后接入英雄武器表，在这里返回 true（或按武器名判断），再把 cl_wpnchange_hl 打开。
static bool WC_HeroWeaponsEnabled(void)
{
	return false;
}

static bool WC_TexOk(const SharedTexture &tex)
{
	// Alive() 里会检查换图代次 + 宽高；换图后旧 texnum 可能被复用成别的图
	return tex && tex->Alive();
}

static void WC_CopyName(char *dst, size_t dstSize, const char *src)
{
	if (!dstSize)
		return;

	if (!src)
	{
		dst[0] = 0;
		return;
	}

	size_t i = 0;
	for (; src[i] && i + 1 < dstSize; ++i)
		dst[i] = src[i];
	dst[i] = 0;
}

static void WC_LowerCopy(char *dst, size_t dstSize, const char *src)
{
	size_t i = 0;
	for (; src[i] && i + 1 < dstSize; ++i)
	{
		char c = src[i];
		if (c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		dst[i] = c;
	}
	dst[i] = 0;
}

// 引擎在大小写敏感的平台（Linux / Android）上找不到大写文件名时，用小写再试一次
static SharedTexture WC_LoadTex(const char *name)
{
	char path[192];

	snprintf(path, sizeof(path), "gfx/vgui/weaponlist/%s", name);
	SharedTexture tex = R_LoadTextureShared(path);
	if (WC_TexOk(tex))
		return tex;

	char lower[160];
	WC_LowerCopy(lower, sizeof(lower), name);
	if (strcmp(lower, name) != 0)
	{
		snprintf(path, sizeof(path), "gfx/vgui/weaponlist/%s", lower);
		tex = R_LoadTextureShared(path);
		if (WC_TexOk(tex))
			return tex;
	}

	return nullptr;
}

// ===== Q 键（lastinv）=====
// 只挂一次：挂上之后引擎把 lastinv 交给客户端命令表，不再自动转发服务端
static void WC_LastInv_f(void)
{
	gEngfuncs.pfnServerCmd("lastinv");	// 原版行为：切上一把武器
	gHUD.m_WeaponChange.TriggerQuickSwitch();
}

// 想自己绑键的话用这个：不切枪，只弹列表
static void WC_QSwitch_f(void)
{
	gHUD.m_WeaponChange.TriggerQuickSwitch();
}

int CHudWeaponChange::Init(void)
{
	m_iFlags = HUD_ACTIVE;

	m_pMode      = CVAR_CREATE("cl_wpnchange", "1", FCVAR_ARCHIVE);
	m_pHighlight = CVAR_CREATE("cl_wpnchange_hl", "0", FCVAR_ARCHIVE);
	m_pTime      = CVAR_CREATE("cl_wpnchange_time", "1.0", FCVAR_ARCHIVE);
	m_pFade      = CVAR_CREATE("cl_wpnchange_fade", "0.16", FCVAR_ARCHIVE);
	m_pScale     = CVAR_CREATE("cl_wpnchange_scale", "1.0", FCVAR_ARCHIVE);
	m_pX         = CVAR_CREATE("cl_wpnchange_x", "10", FCVAR_ARCHIVE);
	m_pY         = CVAR_CREATE("cl_wpnchange_y", "0.55", FCVAR_ARCHIVE);

	m_texBg.reset();
	m_texBgH.reset();

	for (int i = 0; i < MAX_ROWS; ++i)
	{
		m_texRow[i].reset();
		m_szRowTex[i][0] = 0;
		m_flRowRetry[i] = -1000.0f;
		m_flRowSlide[i] = 0.0f;
		m_flSlideFrom[i] = 0.0f;
		m_flSlideTo[i] = 0.0f;
		m_flSlideStart[i] = 0.0f;
		m_rows[i] = nullptr;
	}

	m_iRowCount = 0;
	m_szWant[0] = 0;
	m_szCur[0] = 0;
	m_szPrev[0] = 0;
	m_iCurId = -1;
	m_iType = PANEL_Q;
	m_bActive = false;
	m_bSeenWeapon = false;
	m_flStart = -1000.0f;
	m_flBgRetryAt = -1000.0f;

	// Q 默认就是 lastinv：在切枪的同一帧把列表弹出来
	gEngfuncs.pfnAddCommand("lastinv", WC_LastInv_f);
	gEngfuncs.pfnAddCommand("cf_qswitch", WC_QSwitch_f);

	gHUD.AddHudElem(this);
	return 1;
}

int CHudWeaponChange::VidInit(void)
{
	LoadBackgrounds();

	// 分辨率变化后行纹理句柄仍然有效；换图时会自动检测失效并重载
	return 1;
}

void CHudWeaponChange::Reset(void)
{
	StopPanel();

	for (int i = 0; i < MAX_ROWS; ++i)
	{
		m_texRow[i].reset();
		m_szRowTex[i][0] = 0;
		m_flRowRetry[i] = -1000.0f;
		m_flRowSlide[i] = 0.0f;
		m_flSlideFrom[i] = 0.0f;
		m_flSlideTo[i] = 0.0f;
		m_flSlideStart[i] = 0.0f;
		m_rows[i] = nullptr;
	}

	m_iRowCount = 0;
	m_szWant[0] = 0;
	m_szCur[0] = 0;
	m_szPrev[0] = 0;
	m_iCurId = -1;
	m_bSeenWeapon = false;
}

void CHudWeaponChange::InitHUDData(void)
{
	// 连服务器 / 换图：把上一张图的武器记录清掉，避免 Q 拿来一把手上没有的枪
	Reset();
}

bool CHudWeaponChange::LoadBackgrounds(void)
{
	m_texBg = WC_LoadTex("CHANGE_WPN_BG");

	// CHANGE_WPN_H_BG 是「英雄武器」才用的高亮底板；基础武器不加载、不显示。
	// 以后要做英雄武器，把 cl_wpnchange_hl 设为 1 即可。
	if (m_pHighlight && m_pHighlight->value > 0.5f && WC_HeroWeaponsEnabled())
		m_texBgH = WC_LoadTex("CHANGE_WPN_H_BG");
	else
		m_texBgH.reset();

	return WC_TexOk(m_texBg) || WC_TexOk(m_texBgH);
}

bool CHudWeaponChange::LoadRowTexture(int row, const char *name)
{
	if (row < 0 || row >= MAX_ROWS)
		return false;

	m_texRow[row].reset();
	m_szRowTex[row][0] = 0;

	if (!name || !name[0])
		return false;

	SharedTexture tex = WC_LoadTex(name);
	if (!WC_TexOk(tex))
		return false;

	m_texRow[row] = tex;
	WC_CopyName(m_szRowTex[row], sizeof(m_szRowTex[row]), name);
	return true;
}

void CHudWeaponChange::BuildRows(void)
{
	m_iRowCount = 0;

	// 槽位顺序就是 CF 右侧列表的顺序：0 主武器 / 1 副武器 / 2 近战 / 3 投掷物 / 4 C4
	for (int slot = 0; slot < MAX_WEAPON_SLOTS; ++slot)
	{
		// 投掷物（he / smoke / flash …）三颗共用一行：
		// 优先显示当前手持或 Q 要切过去的那颗，否则显示槽位里第一颗，只占一行。
		if (slot == 3)
		{
			WEAPON *best = nullptr;
			for (int pos = 0; pos < MAX_WEAPON_POSITIONS; ++pos)
			{
				WEAPON *p = gWR.GetWeaponSlot(slot, pos);
				if (!p || !p->iId || !p->szName[0])
					continue;

				if (!best)
					best = p;

				if ((m_szWant[0] && strcmp(p->szName, m_szWant) == 0) ||
					(m_szCur[0] && strcmp(p->szName, m_szCur) == 0))
				{
					best = p;
					break;
				}
			}

			if (best && m_iRowCount < MAX_ROWS)
				m_rows[m_iRowCount++] = best;
			continue;
		}

		for (int pos = 0; pos < MAX_WEAPON_POSITIONS; ++pos)
		{
			WEAPON *p = gWR.GetWeaponSlot(slot, pos);
			if (!p || !p->iId || !p->szName[0])
				continue;

			// 同一个武器对象被塞进多个槽时只显示一次
			bool dup = false;
			for (int k = 0; k < m_iRowCount; ++k)
			{
				if (m_rows[k] == p)
				{
					dup = true;
					break;
				}
			}
			if (dup)
				continue;

			if (m_iRowCount >= MAX_ROWS)
				return;

			m_rows[m_iRowCount++] = p;
		}
	}
}

void CHudWeaponChange::StopPanel(void)
{
	m_bActive = false;
	m_flStart = -1000.0f;
}

void CHudWeaponChange::StartPanel(int type, const char *weapon)
{
	if (!weapon || !weapon[0])
		return;

	// 每次重新弹出：所有行从原点开始展开
	// （参考视频：没切到的行向右后滑 0.10 行宽，选中的那行向左滑出；淡出前再一起同步回原点）
	for (int i = 0; i < MAX_ROWS; ++i)
	{
		m_flRowSlide[i] = 0.0f;
		m_flSlideFrom[i] = 0.0f;
		m_flSlideTo[i] = 0.0f;
		m_flSlideStart[i] = gHUD.m_flTime;
	}
	m_iType = type;
	m_bActive = true;
	m_flStart = gHUD.m_flTime;
	WC_CopyName(m_szWant, sizeof(m_szWant), weapon);
}

int CHudWeaponChange::GetMode(void) const
{
	if (!m_pMode)
		return 0;

	int mode = (int)m_pMode->value;
	if (mode < 0) mode = 0;
	if (mode > 2) mode = 2;
	return mode;
}

bool CHudWeaponChange::IsEnabled(void) const
{
	return GetMode() > 0;
}

void CHudWeaponChange::TriggerQuickSwitch(void)
{
	if (!IsEnabled())
		return;

	if (g_iUser1)		// 观战 / 自由视角不弹
		return;

	if (gHUD.m_fPlayerDead)	// 死了不弹
		return;

	// Q 要切到的是「上一把」；还没记录过（刚出生）就退化成当前这把
	const char *target = (m_szPrev[0]) ? m_szPrev : m_szCur;
	if (!target[0])
		return;

	StartPanel(PANEL_Q, target);
}

void CHudWeaponChange::Think(void)
{
	WEAPON *pw = gHUD.m_Ammo.m_pWeapon;

	if (!pw || !pw->szName[0])
		return;

	const bool changed = (pw->iId != m_iCurId) || strcmp(m_szCur, pw->szName) != 0;
	if (!changed)
		return;

	if (!m_bSeenWeapon)
	{
		// 第一次拿到武器（出生 / 换图）：只记基线，不弹列表
		m_bSeenWeapon = true;
		WC_CopyName(m_szCur, sizeof(m_szCur), pw->szName);
		m_iCurId = pw->iId;
		return;
	}

	// 切枪前的这把就是 Q 要切回去的目标
	WC_CopyName(m_szPrev, sizeof(m_szPrev), m_szCur);
	WC_CopyName(m_szCur, sizeof(m_szCur), pw->szName);
	m_iCurId = pw->iId;

	if (m_bActive)
	{
		// Q 真正生效了：把高亮行换成服务端确认的武器（不重启动画）
		if (strcmp(m_szWant, m_szCur) != 0)
			WC_CopyName(m_szWant, sizeof(m_szWant), m_szCur);
	}
	else if (GetMode() >= 2)
	{
		StartPanel(PANEL_NORMAL, m_szCur);
	}
}

int CHudWeaponChange::Draw(float fTime)
{
	if (!m_bActive)
		return 1;

	if (!IsEnabled())
	{
		StopPanel();
		return 1;
	}

	// 只在 CF 风格新 HUD 下显示：和右下角枪显（weaponicon）用同一套开关
	if (!gHUD.m_androidhud || !gHUD.m_androidhud->value)
		return 1;

	if (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL))
		return 1;

	if (g_iUser1 || gHUD.m_fPlayerDead)
		return 1;

	// 狙击开镜（FOV<90）时不弹，和 ammo.cpp 的 indicator 同一套规则
	if (gHUD.m_iFOV > 0 && gHUD.m_iFOV < 90)
		return 1;

	// 收集身上所有武器（rgSlots 已按槽位/槽位内顺序排好）
	BuildRows();
	if (m_iRowCount <= 0)
	{
		// 极少见：客户端还没收到 WeaponList，退化成只显示手上这把
		WEAPON *pw = gHUD.m_Ammo.m_pWeapon;
		if (!pw || !pw->szName[0])
			return 1;

		m_rows[0] = pw;
		m_iRowCount = 1;
	}

	// 换图后底板纹理可能已经被 flush：发现失效立刻重载，之后 1 秒最多试一次
	if (!WC_TexOk(m_texBg) && !WC_TexOk(m_texBgH))
	{
		if (gHUD.m_flTime >= m_flBgRetryAt)
		{
			LoadBackgrounds();
			m_flBgRetryAt = gHUD.m_flTime + 1.0f;
		}
	}

	CTextureRef *pBg = WC_TexOk(m_texBg) ? m_texBg.get() : (WC_TexOk(m_texBgH) ? m_texBgH.get() : nullptr);
	CTextureRef *pBgH = WC_TexOk(m_texBgH) ? m_texBgH.get() : pBg;
	if (!pBg)
		return 1;

	const bool bHl = (m_pHighlight && m_pHighlight->value > 0.5f) && WC_HeroWeaponsEnabled();

	// ===== 出场/消失：按参考视频 =====
	// 视频里武器列表是「瞬间出现」（1 帧就到全不透明），然后原地淡出
	// （视频约 0.9s，实测偏慢；默认 0.45s，用 ease-out）。
	//   t=0 直接满 alpha -> 保持 cl_wpnchange_time 秒（默认 1s）-> ease-out 淡出 cl_wpnchange_fade 秒
	float flDur = (m_pTime && m_pTime->value > 0.0f) ? m_pTime->value : 1.0f;
	float flFade = (m_pFade && m_pFade->value > 0.05f) ? m_pFade->value : 0.16f;

	float t = gHUD.m_flTime - m_flStart;
	if (t < 0.0f)
		t = 0.0f;

	if (t >= flDur + flFade)
	{
		StopPanel();
		return 1;
	}

	// 不做淡入、不做位移：视频里就是瞬现
	// 淡出必须「一开始就肉眼可见」：和后滑同时启动，用 ease-out（开头快、尾巴软）。
	// 这样回位的过程里面板已经在明显变淡，而不是回完才淡。
	float outK = 1.0f;
	if (t > flDur)
	{
		float x = (t - flDur) / flFade;
		if (x > 1.0f) x = 1.0f;
		float y = 1.0f - x;
		outK = y * y;		// 和后滑同起同落：滑回原点时正好 alpha=0
	}
	if (outK < 0.0f) outK = 0.0f;
	if (outK > 1.0f) outK = 1.0f;

	const float flAlpha = outK;


	// ===== 尺寸/位置（HUD 虚拟像素，绘制时 ×hud_scale）=====
	float flScale = (m_pScale && m_pScale->value > 0.1f) ? m_pScale->value : 1.0f;
	float flRowW = (float)ScreenWidth * 0.19f * flScale;
	if (flRowW < 180.0f) flRowW = 180.0f;
	if (flRowW > 460.0f) flRowW = 460.0f;

	float flRowH = flRowW * 0.25f;		// 底板原图 256x64
	float flGap = flRowH * 0.12f;
	float flTotalH = (float)m_iRowCount * flRowH + (float)(m_iRowCount - 1) * flGap;

	// 行数多 / 分辨率低时整体缩小，保证不超出屏幕
	float flMaxH = (float)ScreenHeight * 0.86f;
	if (flTotalH > flMaxH && flTotalH > 0.0f)
	{
		float k = flMaxH / flTotalH;
		flRowW *= k;
		flRowH *= k;
		flGap *= k;
		flTotalH = (float)m_iRowCount * flRowH + (float)(m_iRowCount - 1) * flGap;
	}

	float flRight = (m_pX && m_pX->value >= 0.0f) ? m_pX->value : 10.0f;
	float flCenterY = (m_pY && m_pY->value > 0.05f && m_pY->value < 0.95f) ? m_pY->value : 0.55f;
	// 基准位置再左移「没切到的行向右后滑」的 0.10 行宽，展开后正好贴右边缘
	const float flFan = flRowW * 0.10f;
	float flX = (float)ScreenWidth - flRight - flRowW - flFan;
	float flY0 = (float)ScreenHeight * flCenterY - flTotalH * 0.5f;

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);

	// 参考视频（缓动版）：
	//  - 出现时所有行在原点，0.30s smoothstep 展开：没切到的行向右 +0.10 行宽，选中的行向左 -0.16 行宽；
	//  - 开始淡出的同时，所有行一起 smoothstep 滑回原点（在前 0.16s 内完成）；
	//  - 淡出用 ease-out（开头快、尾巴软）。
	const float flSlideTime = 0.30f;		// 展开缓动时长（smoothstep），放慢一点
	const float flReturnTime = 0.16f;		// 回位缓动时长（跟淡出同步，快一点）
	const float flSlideOut = flRowW * 0.16f;	// 选中行相对原点左滑（视觉上比其它行多出 0.26 行宽）
	// 回位和淡出同时开始：滑回原点发生在淡出的前 0.16s 里，而不是淡出前就回完
	const float flReturnAt = flDur;

	for (int i = 0; i < m_iRowCount; ++i)
	{
		WEAPON *p = m_rows[i];
		const bool bThisHl = (strcmp(p->szName, m_szWant) == 0);

		// 展开：选中行向左滑 0.16 行宽，没被切到的行向右后滑 0.10 行宽；
		// 开始淡出时：所有行一起同步回到原点
		float flTarget = 0.0f;
		if (t < flReturnAt)
			flTarget = bThisHl ? -flSlideOut : flFan;

		// 目标变了就重新起一段缓动；smoothstep 起手/收尾都更软
		float flDiff = flTarget - m_flSlideTo[i];
		if (flDiff > 0.01f || flDiff < -0.01f)
		{
			m_flSlideFrom[i] = m_flRowSlide[i];
			m_flSlideTo[i] = flTarget;
			m_flSlideStart[i] = gHUD.m_flTime;
		}

		// 回位段（目标 0）用 0.16s，展开段用 0.30s
		float flSeg = (m_flSlideTo[i] > 0.01f || m_flSlideTo[i] < -0.01f) ? flSlideTime : flReturnTime;
		float k = (gHUD.m_flTime - m_flSlideStart[i]) / flSeg;
		if (k < 0.0f) k = 0.0f;
		if (k > 1.0f) k = 1.0f;
		float e = k * k * (3.0f - 2.0f * k);
		m_flRowSlide[i] = m_flSlideFrom[i] + (m_flSlideTo[i] - m_flSlideFrom[i]) * e;

		// 行纹理：名字变了或失效就重载（缺图时 1.5 秒最多重试一次，避免刷屏）
		if (!WC_TexOk(m_texRow[i]) || strcmp(m_szRowTex[i], p->szName) != 0)
		{
			if (gHUD.m_flTime >= m_flRowRetry[i])
			{
				if (!LoadRowTexture(i, p->szName))
					m_flRowRetry[i] = gHUD.m_flTime + 1.5f;
			}
		}

		int ia = (int)(flAlpha * 255.0f);
		if (ia <= 0)
			continue;

		// 非高亮行稍微压暗，突出"要切过去"的那把
		// 只有启用英雄武器高亮底板时，非高亮行才压暗；基础武器所有行一视同仁
		if (bHl && !bThisHl)
			ia = (int)(ia * 0.92f);
		if (ia <= 0)
			continue;
		if (ia > 255)
			ia = 255;

		// 参考视频：不滑动，原地显示/淡出（高亮行另有向左滑出的偏移）
		float x = flX + m_flRowSlide[i];
		float y = flY0 + (float)i * (flRowH + flGap);

		CTextureRef *bg = (bThisHl && bHl) ? pBgH : pBg;

		gEngfuncs.pTriAPI->Color4ub(255, 255, 255, ia);
		bg->Bind();
		DrawUtils::Draw2DQuadScaled(x, y, x + flRowW, y + flRowH);

		// 枪身剪影和底板是同一张 256x64 画布：按同一矩形叠上去
		if (WC_TexOk(m_texRow[i]))
		{
			const int iw = m_texRow[i]->w();
			const int ih = m_texRow[i]->h();
			if (iw > 0 && ih > 0)
			{
				float h = flRowW * (float)ih / (float)iw;
				float yy = y + (flRowH - h) * 0.5f;

				m_texRow[i]->Bind();
				DrawUtils::Draw2DQuadScaled(x, yy, x + flRowW, yy + h);
			}
		}
	}

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	return 1;
}
