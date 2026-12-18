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
#include "moe_cfg.h"

#include <string.h>
#include <stdio.h>
#include <map>
#include <string>
#include <vector>

// 纹理是否真的还能用：换图时引擎会把 GL 纹理槽整体释放，
// 旧的 texnum 不会变 0，但槽里的宽高会被清掉，此时 bind 上去就是黑块
// 英雄武器表还没接进来：按最新源码口径，H_BG 只给英雄武器用，当前一律返回 false。
// 以后要做英雄武器，在这里按武器名返回 true，再把 cl_wpnchange_hl 设为 1。
static bool WC_HeroWeaponsEnabled(void)
{
	return false;
}

static bool WC_TexOk(const SharedTexture &tex)
{
	return tex && tex->texnum() > 0 && tex->w() > 0 && tex->h() > 0;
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

// 只取文件名（去掉目录和扩展名，用于比对引擎里这条纹理的身份）
static const char *WC_BaseName(const char *path)
{
	if (!path) return "";

	const char *slash = strrchr(path, '/');
	const char *name = slash ? slash + 1 : path;
	const char *bslash = strrchr(name, '\\');
	if (bslash) name = bslash + 1;
	return name;
}

// 纹理"验明正身"：换图重新加载后，GL 纹理号可能被别的图复用，
// 宽高都 >0 也照样会画出别的纹理。这里拿引擎记录的文件名和期望的名字比一次，
// 名字不一致就当它失效，交给调用方按原路径重载。
static bool WC_TexIs(const SharedTexture &tex, const char *wantName)
{
	if (!WC_TexOk(tex) || !wantName || !wantName[0])
		return WC_TexOk(tex);

	if (!g_iXash || !gRenderAPI.GL_TextureName)
		return true;

	const char *real = gRenderAPI.GL_TextureName(tex->texnum());
	if (!real || !real[0])
		return true;		// 引擎没记录名字（运行时生成的图）只能信它

	char a[64], b[64];
	WC_CopyName(a, sizeof(a), WC_BaseName(real));
	WC_CopyName(b, sizeof(b), wantName);

	// 去掉扩展名（引擎里存的是 "xxx.tga" 或不带扩展的两种写法）
	char *dotA = strrchr(a, '.');
	if (dotA && !stricmp(dotA, ".tga")) *dotA = 0;
	char *dotB = strrchr(b, '.');
	if (dotB && !stricmp(dotB, ".tga")) *dotB = 0;

	return !stricmp(a, b);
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

// 依次试几个候选路径（原位 / 带 .tga / 小写 / armory 下的副本），
// 命中的那条记到 outPath 里，方便面板上打调试信息定位到底是哪张图
// 本模块加载的纹理一律登记在这张表里，永不析构。
// 引擎的 GL_LoadTexture 是按路径全局共享同一个 texnum 的：只要有一方在析构里
// GL_FreeTexture，就会把别处正在用的槽一起清掉（丢枪/切枪时刷行纹理，会把
// CHANGE_WPN_BG 的槽也清成空，面板下一帧就变没底）。所以这里只增不删，
// 失效了交给 CTextureRef::Bind() 按原路径重载。
static std::map<std::string, SharedTexture> &WC_TexCache(void)
{
	static std::map<std::string, SharedTexture> cache;
	return cache;
}

// 已经失效的纹理句柄都攒在这里，永不析构：CTextureRef 的析构会按 texnum 调
// GL_FreeTexture，而换图之后这个 texnum 早被引擎分给了别的贴图，
// 一析构就会把别人的图删掉，表现成"面板里冒出别的纹理"。
static std::vector<SharedTexture> &WC_TexGraveyard(void)
{
	static std::vector<SharedTexture> grave;
	return grave;
}

// 句柄退役：只搬进坟场，绝不析构（句柄上记的 texnum 可能已经是别人的图了）
static void WC_RetireTexture(SharedTexture &tex)
{
	if (tex)
	{
		WC_TexGraveyard().push_back(tex);
		tex.reset();
	}
}

using cl::MCFG_Str;

// 右侧武器行的枪身图：和右下角枪显共用同一套配置
// 只认 scripts/weapon_<武器>.txt 的 WeaponIcon 键，路径固定 gfx/vgui/weaponlist/<值>
// 没写该键 = 这一行不画枪身（cpp 不给默认文件名）
static void WC_RowIconName(const char *name, char *out, size_t outSize)
{
	out[0] = 0;
	if (!name || !name[0])
		return;

	const char *v = MCFG_Str(name, "WeaponIcon", "");
	if (!v || !v[0])
		return;

	snprintf(out, outSize, "%s", v);

	size_t len = strlen(out);
	if (len > 4 && !stricmp(out + len - 4, ".tga"))
		out[len - 4] = 0;
}

static SharedTexture WC_LoadTexEx(const char *name, char *outPath, int outSize)
{
	// 只用 gfx/vgui/weaponlist 一个目录（和右下角枪显一致）
	static const char *dirs[] = {
		"gfx/vgui/weaponlist/%s",
		"gfx/vgui/weaponlist/%s.tga",
	};

	if (outPath && outSize > 0) outPath[0] = 0;
	if (!name || !name[0]) return nullptr;

	char lower[160];
	WC_LowerCopy(lower, sizeof(lower), name);
	const bool bHasLower = (strcmp(lower, name) != 0);

	for (int d = 0; d < (int)(sizeof(dirs) / sizeof(dirs[0])); ++d)
	{
		for (int pass = 0; pass < 2; ++pass)
		{
			const char *nm = (pass == 0) ? name : lower;
			if (pass == 1 && !bHasLower) continue;

			char path[192];
			snprintf(path, sizeof(path), dirs[d], nm);

			// 命中缓存也要验明正身：换图/换分辨率后引擎会把这些 GL 槽释放再分给别的贴图，
			// 旧 texnum 的宽高照样 >0，只靠验活发现不了，画出来就是别人的图。
			std::map<std::string, SharedTexture> &cache = WC_TexCache();
			auto it = cache.find(std::string(path));
			if (it != cache.end() && it->second)
			{
				SharedTexture slot = it->second;

				if (!WC_TexOk(slot))
					slot->Bind(0);		// 槽被 flush 成空：按原路径重载，对象本身不重建

				if (WC_TexOk(slot) && WC_TexIs(slot, WC_BaseName(path)))
				{
					it->second = slot;
					if (outPath) WC_CopyName(outPath, outSize, path);
					return slot;
				}

				// 名字对不上 = 这个 texnum 现在装的是别的图：直接换一个新句柄。
				// 旧句柄丢进坟场，绝不让它析构 —— 它记着的 texnum 已经归别人了，
				// 析构里的 GL_FreeTexture 会把别人正在用的槽清掉（就是这条把整列画花的原因）。
				WC_TexGraveyard().push_back(slot);
				cache.erase(it);

				SharedTexture fresh = R_LoadTextureShared(path);
				if (WC_TexOk(fresh) && WC_TexIs(fresh, WC_BaseName(path)))
				{
					cache[std::string(path)] = fresh;
					if (outPath) WC_CopyName(outPath, outSize, path);
					return fresh;
				}

				if (fresh)
					WC_TexGraveyard().push_back(fresh);

				continue;
			}

			SharedTexture tex = R_LoadTextureShared(path);
			// 引擎是按名字去重的：路径命中后拿到的槽可能是别的图被回收复用的同一个槽，
			// 宽高都 >0 但画出来完全不是这张图。这里按引擎记录的文件名再验一次，
				// 对不上就丢掉，继续试下一个候选路径，绝不留一个"看着有效"的错图。
			if (WC_TexOk(tex) && !WC_TexIs(tex, WC_BaseName(path)))
			{
				WC_TexGraveyard().push_back(tex);
				continue;
			}
			if (WC_TexOk(tex))
			{
				cache[std::string(path)] = tex;
				if (outPath) WC_CopyName(outPath, outSize, path);
				return tex;
			}
		}
	}

	return nullptr;
}

static SharedTexture WC_LoadTex(const char *name)
{
	return WC_LoadTexEx(name, nullptr, 0);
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
	m_pTime      = CVAR_CREATE("cl_wpnchange_time", "1.0", FCVAR_ARCHIVE);
	m_pFade      = CVAR_CREATE("cl_wpnchange_fade", "0.16", FCVAR_ARCHIVE);
	m_pScale     = CVAR_CREATE("cl_wpnchange_scale", "1.0", FCVAR_ARCHIVE);
	m_pX         = CVAR_CREATE("cl_wpnchange_x", "10", FCVAR_ARCHIVE);
	m_pY         = CVAR_CREATE("cl_wpnchange_y", "0.55", FCVAR_ARCHIVE);
	// 数字键 1..6 换枪也弹面板（1=弹，0=只在 Q 时弹）
	m_pNumKey    = CVAR_CREATE("cl_wpnchange_num", "1", FCVAR_ARCHIVE);

	WC_RetireTexture(m_texBg);

	for (int i = 0; i < MAX_SLOT_ROWS; ++i)
		m_bSlotSeen[i] = false;

	for (int i = 0; i < MAX_ROWS; ++i)
	{
		WC_RetireTexture(m_texRow[i]);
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
		WC_RetireTexture(m_texRow[i]);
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
	m_iKnownCount = 0;

	for (int i = 0; i < MAX_SLOT_ROWS; ++i)
		m_bSlotSeen[i] = false;
}

void CHudWeaponChange::InitHUDData(void)
{
	// 连服务器 / 换图：把上一张图的武器记录清掉，避免 Q 拿来一把手上没有的枪
	Reset();
}

bool CHudWeaponChange::LoadBackgrounds(void)
{
	// 整列只用原版 CHANGE_WPN_BG.tga：不再加载/绘制自绘的高亮底板
	m_texBg = WC_LoadTexEx("CHANGE_WPN_BG", m_szBgPath, sizeof(m_szBgPath));

	return WC_TexOk(m_texBg);
}

bool CHudWeaponChange::LoadRowTexture(int row, const char *name)
{
	if (row < 0 || row >= MAX_ROWS)
		return false;

	m_szRowTex[row][0] = 0;

	if (!name || !name[0])
	{
		WC_RetireTexture(m_texRow[row]);
		return false;
	}

	// 图名走 weapon txt（WeaponIcon），和右下角枪显同一套配置
	char icon[128];
	WC_RowIconName(name, icon, sizeof(icon));

	m_szRowTex[row][0] = 0;

	if (!icon[0])
	{
		WC_RetireTexture(m_texRow[row]);
		return false;
	}

	SharedTexture tex = WC_LoadTexEx(icon, m_szRowPath[row], sizeof(m_szRowPath[row]));
	if (!WC_TexOk(tex))
	{
		WC_RetireTexture(m_texRow[row]);
		return false;
	}

	m_texRow[row] = tex;
	WC_CopyName(m_szRowTex[row], sizeof(m_szRowTex[row]), name);
	return true;
}

// 这把这把武器现在还在不在身上：逐槽扫一遍 gWR 指针 + iId。
// 丢枪时客户端可能只是把 iId 归零、指针还留在槽里，或者把指针摘掉但 iId 还是旧值，
// 只判 iId 会漏，所以两边一起看。
static bool WC_OwnsWeapon(WEAPON *p)
{
	if (!p || !p->iId || !p->szName[0])
		return false;

	for (int slot = 0; slot < MAX_WEAPON_SLOTS; ++slot)
	{
		for (int pos = 0; pos < MAX_WEAPON_POSITIONS; ++pos)
		{
			WEAPON *q = gWR.GetWeaponSlot(slot, pos);
			if (q == p && q->iId && q->szName[0])
				return true;
		}
	}

	return false;
}

void CHudWeaponChange::BuildRows(void)
{
	m_iRowCount = 0;

	// 按槽位排，一个槽位固定一行：0 主武器 / 1 副武器 / 2 近战 / 3 投掷物 / 4 C4
	// 槽位在这条命里出现过武器就一直留行；丢光以后那一行只留底板，不再画枪身。
	for (int slot = 0; slot < MAX_WEAPON_SLOTS && slot < MAX_SLOT_ROWS; ++slot)
	{
		WEAPON *preferred = nullptr;

		for (int pos = 0; pos < MAX_WEAPON_POSITIONS; ++pos)
		{
			WEAPON *p = gWR.GetWeaponSlot(slot, pos);
			if (!p || !p->iId || !p->szName[0])
				continue;

			m_bSlotSeen[slot] = true;

			if (!preferred)
				preferred = p;

			// 投掷物（he / smoke / flash …）三颗共用一行：
			// 优先显示当前手持或 Q 要切过去的那颗
			if (slot == 3 &&
				((m_szWant[0] && strcmp(p->szName, m_szWant) == 0) ||
				(m_szCur[0] && strcmp(p->szName, m_szCur) == 0)))
			{
				preferred = p;
				break;
			}
		}

		// 这条命里出现过的槽位一直留行：丢掉某把枪时那一格底板还在（只藏枪身），
		// 不会因为丢枪重弹列表就少一格
		if (!m_bSlotSeen[slot])
			continue;

		if (m_iRowCount >= MAX_ROWS)
			break;

		m_rows[m_iRowCount] = preferred;	// nullptr = 这个槽位现在空的，仍然占一行底板
		m_iRowSlot[m_iRowCount] = slot;
		m_iRowCount++;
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
	WC_CopyName(m_szWant, sizeof(m_szWant), weapon);

	// 打开瞬间定一次行列表（之后只有武器真的消失才减行，不会因为切枪顺序变来变去）
	BuildRows();

	// 身上真正还在的武器只有一把（典型就是只剩近战刀）时右侧什么都不弹：
	// CF 里单把武器按 Q 不出武器条，也不铺底板。注意这里数的是"有枪的行"，
	// 不是行数 —— 丢枪留下的空底板行不算。
	int iOwned = 0;
	for (int i = 0; i < m_iRowCount; ++i)
	{
		WEAPON *p = m_rows[i];
		if (p && p->iId && p->szName[0])
			iOwned++;
	}

	if (iOwned <= 1)
	{
		m_bActive = false;
		m_flStart = -1000.0f;
		return;
	}

	m_iType = type;
	m_bActive = true;
	m_flStart = gHUD.m_flTime;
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
	// 拾取武器：身上的武器表里新出现一把（iId 没记录过）就弹一次右侧列表，
	// 高亮刚捡到的那把 —— CF 里捡枪也是"获得武器"的提示
	{
		WEAPON *owned[MAX_ROWS];
		int nOwned = 0;

		for (int slot = 0; slot < MAX_WEAPON_SLOTS && nOwned < MAX_ROWS; ++slot)
		{
			for (int pos = 0; pos < MAX_WEAPON_POSITIONS && nOwned < MAX_ROWS; ++pos)
			{
				WEAPON *p = gWR.GetWeaponSlot(slot, pos);
				if (!p || !p->iId || !p->szName[0])
					continue;

				bool dup = false;
				for (int k = 0; k < nOwned; ++k)
				{
					if (owned[k] == p) { dup = true; break; }
				}
				if (!dup)
					owned[nOwned++] = p;
			}
		}

		WEAPON *picked = nullptr;
		for (int i = 0; i < nOwned; ++i)
		{
			bool known = false;
			for (int k = 0; k < m_iKnownCount; ++k)
			{
				// 狙击开镜/关镜会换模型、iId 跟着变，但名字不变 —— 名字命中就不算"新枪"
				if (m_iKnownId[k] == owned[i]->iId ||
					strcmp(m_szKnownName[k], owned[i]->szName) == 0)
				{
					known = true;
					break;
				}
			}
			if (!known)
				picked = owned[i];		// 取最后新出现的一把（一次捡多把时以最后为准）
		}

		if (picked && m_iKnownCount > 0 && !m_bActive)
			StartPanel(PANEL_NORMAL, picked->szName);

		// 更新"已知武器"快照：每帧都同步 id 和名字。
		// 只在"数量变了"时才更新会漏掉开镜这种 id 变化，下一帧又当成新枪弹一次。
		m_iKnownCount = nOwned;
		for (int i = 0; i < nOwned; ++i)
		{
			m_iKnownId[i] = owned[i]->iId;
			WC_CopyName(m_szKnownName[i], sizeof(m_szKnownName[i]), owned[i]->szName);
		}
	}

	WEAPON *pw = gHUD.m_Ammo.m_pWeapon;

	if (!pw || !pw->szName[0])
		return;

	// 只认"武器名字变了"：狙击开镜/关镜会换 v_/w_ 模型、iId 会跟着变，
	// 但武器还是同一把 —— 用 iId 判定会在每次开镜、关镜都误弹一次列表
	const bool changed = (strcmp(m_szCur, pw->szName) != 0);
	m_iCurId = pw->iId;		// id 仍然同步，只是不作为"换枪"的依据
	if (!changed)
		return;

	if (!m_bSeenWeapon)
	{
		// 第一次拿到武器（出生 / 换图 / 部署）：记基线的同时弹一次列表，
		// 高亮当前手上这把 —— CF 里"部署/拿到武器"就显示右侧武器条，不靠 Q 键触发
		m_bSeenWeapon = true;
		WC_CopyName(m_szPrev, sizeof(m_szPrev), pw->szName);
		WC_CopyName(m_szCur, sizeof(m_szCur), pw->szName);
		m_iCurId = pw->iId;

		if (IsEnabled() && !m_bActive)
			StartPanel(PANEL_NORMAL, m_szCur);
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
	else if (IsEnabled())
	{
		// 狙击开镜（FOV<90）时换枪不弹：和 Draw 里的规则保持一致，避免关镜后突然冒出来
		if (gHUD.m_iFOV > 0 && gHUD.m_iFOV < 90)
			return;

		// 任意换枪（数字键 / 滚轮 / 捡枪后切回）都弹一次，高亮刚切到的那把；
		// 不再限定 Q 键（cl_wpnchange 只保留 0 = 总开关关掉）
		StartPanel(PANEL_NORMAL, m_szCur);
	}
}

// 底板长度按狙击（AWP）枪身的可见范围来定：weapon_awp.tga 的 alpha 包围盒是 x=7..181，
// 所有武器行都用同一段长度，底板左右边框正好贴着枪身，右边不再多出一截。
#define WC_BG_PX0 7
#define WC_BG_PX1 181
#define WC_BG_PAD 6		// 左右各留 6px（256 画布坐标）空隙，枪身不贴边框

// 把整张底板图（uv 0..1）压进给定矩形：边框保持不变，只缩短长度
static void WC_DrawBgQuad(float x1, float y1, float x2, float y2)
{
	float s = gHUD.m_flScale;
	x1 *= s; y1 *= s; x2 *= s; y2 *= s;

	gEngfuncs.pTriAPI->Begin(TRI_QUADS);

	gEngfuncs.pTriAPI->TexCoord2f(0, 0);
	gEngfuncs.pTriAPI->Vertex3f(x1, y1, 0);

	gEngfuncs.pTriAPI->TexCoord2f(0, 1);
	gEngfuncs.pTriAPI->Vertex3f(x1, y2, 0);

	gEngfuncs.pTriAPI->TexCoord2f(1, 1);
	gEngfuncs.pTriAPI->Vertex3f(x2, y2, 0);

	gEngfuncs.pTriAPI->TexCoord2f(1, 0);
	gEngfuncs.pTriAPI->Vertex3f(x2, y1, 0);

	gEngfuncs.pTriAPI->End();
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

	// 丢枪/切图后 iId 归零不再删行：行数和槽位保持面板弹出那一刻的样子，
	// 丢掉的那把只把枪身 tga 藏掉，CHANGE_WPN_BG 底板照常留着

	if (m_iRowCount <= 0)
	{
		// 极少见：客户端还没收到 WeaponList，退化成只显示手上这把
		WEAPON *pw = gHUD.m_Ammo.m_pWeapon;
		if (!pw || !pw->szName[0])
			return 1;

		m_rows[0] = pw;
		m_iRowCount = 1;
	}

	// 换图后底板纹理可能已经被 flush / 纹理号被别的图复用：
	// 宽高正常但文件名对不上，就当失效重载，之后 1 秒最多试一次
	if (!WC_TexIs(m_texBg, "CHANGE_WPN_BG"))
	{
		if (gHUD.m_flTime >= m_flBgRetryAt)
		{
			LoadBackgrounds();
			m_flBgRetryAt = gHUD.m_flTime + 1.0f;
		}
	}

	CTextureRef *pBg = WC_TexOk(m_texBg) ? m_texBg.get() : nullptr;

	if (!pBg)
		return 1;

	// ===== 出场/消失：按参考视频 =====
	// 视频里武器列表是「瞬间出现」（1 帧就到全不透明），然后原地淡出
	// （视频约 0.9s，实测偏慢；默认 0.45s，用 ease-out）。
	//   t=0 直接满 alpha -> 保持 cl_wpnchange_time 秒（默认 1s）-> ease-out 淡出 cl_wpnchange_fade 秒
	float flDur = (m_pTime && m_pTime->value > 0.0f) ? m_pTime->value : 1.0f;
	float flFade = (m_pFade && m_pFade->value > 0.05f) ? m_pFade->value : 0.16f;

	// 淡出时长至少 0.25s：避免 0.16s 那种看起来像"直接切掉"的硬消失。
	// 必须在下面的总时长判断之前夹住，否则面板会在还没淡到 0 时就停掉。
	if (flFade < 0.25f)
		flFade = 0.25f;

	float t = gHUD.m_flTime - m_flStart;
	if (t < 0.0f)
		t = 0.0f;

	if (t >= flDur + flFade)
	{
		StopPanel();
		return 1;
	}

	// 不做淡入、不做位移：视频里就是瞬现。
	// 淡出：和后滑同时启动，用 smoothstep（两头都软）渐变消失，滑回原点时 alpha=0。
	float fadeP = 0.0f;		// 淡出进度 0..1（未切到的行按它继续变暗到全黑）
	float outK = 1.0f;
	if (t > flDur)
	{
		float x = (t - flDur) / flFade;
		if (x > 1.0f) x = 1.0f;
		fadeP = x;
		outK = 1.0f - x * x * (3.0f - 2.0f * x);	// smoothstep 反向：255 -> 0 渐变
	}
	if (outK < 0.0f) outK = 0.0f;
	if (outK > 1.0f) outK = 1.0f;

	const float flAlpha = outK;


	// ===== 尺寸/位置（HUD 虚拟像素，绘制时 ×hud_scale）=====
	// 整体做成原来的 75%（右侧这块太占屏），cl_wpnchange_scale 仍可在此基础上再乘
	float flScale = (m_pScale && m_pScale->value > 0.1f) ? m_pScale->value : 1.0f;
	flScale *= 0.75f;

	float flRowW = (float)ScreenWidth * 0.19f * flScale;
	if (flRowW < 120.0f) flRowW = 120.0f;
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

	// 没切到的行：滑到停留位置的这段保持全亮（不再压半亮度），
	// 到位（0.30s）之后直接开始慢慢消失（亮度和 alpha 一起往下掉），直到面板结束归 0；
	// 开始回位时它们已经淡成残影，跟着一起滑回去。
	float rowFade = 0.0f;
	{
		float fadeSpan = (flDur + flFade) - flSlideTime;
		if (fadeSpan < 0.05f) fadeSpan = 0.05f;
		float r = (t - flSlideTime) / fadeSpan;
		if (r < 0.0f) r = 0.0f;
		if (r > 1.0f) r = 1.0f;
		rowFade = r * r * (3.0f - 2.0f * r);	// smoothstep
	}

	for (int i = 0; i < m_iRowCount; ++i)
	{
		WEAPON *p = m_rows[i];
		const bool bHas = WC_OwnsWeapon(p);		// 这把还在身上（丢了就是 false，同一帧就生效）
		const bool bThisHl = bHas && (strcmp(p->szName, m_szWant) == 0);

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

		// 行纹理：还在身上的武器，名字变了或失效就重载（缺图时 1.5 秒最多重试一次）
		if (bHas)
		{
			// 贴图文件名现在来自 weapon txt 的 WeaponIcon，所以按图名验活，不能拿类名比
			char icon[128];
			WC_RowIconName(p->szName, icon, sizeof(icon));

			bool bStale = (strcmp(m_szRowTex[i], p->szName) != 0);
			if (!bStale)
			{
				if (icon[0])
					bStale = !WC_TexIs(m_texRow[i], icon);
				else
					bStale = (m_texRow[i] != nullptr);
			}

			if (bStale && gHUD.m_flTime >= m_flRowRetry[i])
			{
				if (!LoadRowTexture(i, p->szName))
					m_flRowRetry[i] = gHUD.m_flTime + 1.5f;
			}
		}
		else if (!bHas)
		{
			// 丢掉的枪：只清枪身贴图，底板继续画
			WC_RetireTexture(m_texRow[i]);
			m_szRowTex[i][0] = 0;
		}

		int ia = (int)(flAlpha * 255.0f);
		if (ia <= 0)
			continue;

		if (ia <= 0)
			continue;
		if (ia > 255)
			ia = 255;

		// 参考视频：不滑动，原地显示/淡出（高亮行另有向左滑出的偏移）
		float x = flX + m_flRowSlide[i];
		float y = flY0 + (float)i * (flRowH + flGap);

		// 亮度/透明度：底板 CHANGE_WPN_BG 和枪身 tga 共用同一个系数，
		// 所以没切到的行是整条（底板+枪身）一起消失，不是只有枪身变暗。
		// 切出来的那把始终全亮；其余行到位后按 rowFade 一路消失（亮度+alpha 同步归 0）
		float flMul = bThisHl ? 1.0f : (1.0f - rowFade);

		int ic = (int)(255.0f * flMul + 0.5f);
		int iaRow = (int)((float)ia * flMul + 0.5f);

		CTextureRef *bg = pBg;

		gEngfuncs.pTriAPI->Color4ub(ic, ic, ic, iaRow);
		bg->Bind();
		// 底板长度统一按狙击（weapon_awp.tga）的可见范围 7..181 裁，
		// 所有武器都用同一段，右边不再多出一截空白
		float bx0 = ((float)WC_BG_PX0 - (float)WC_BG_PAD) / 256.0f;
		float bx1 = ((float)WC_BG_PX1 + (float)WC_BG_PAD) / 256.0f;
		if (bx0 < 0.0f) bx0 = 0.0f;
		if (bx1 > 1.0f) bx1 = 1.0f;

		WC_DrawBgQuad(x + flRowW * bx0, y, x + flRowW * bx1, y + flRowH);

		if (!bHas)
			continue;		// 空槽：底板已经画好，不再画枪身和文字

		// 缺图时直接写武器名，列表不会出现"空行"
		// 枪身剪影和底板是同一张 256x64 画布：按同一矩形叠上去
		if (!WC_TexOk(m_texRow[i]))
		{
			char label[64];
			WC_CopyName(label, sizeof(label), p->szName);
			gEngfuncs.pfnDrawString((int)x + 10, (int)(y + (flRowH - 10) * 0.5f),
				label, ic, ic, ic);
		}
		else
		{
			const int iw = m_texRow[i]->w();
			const int ih = m_texRow[i]->h();
			if (iw > 0 && ih > 0)
			{
				float h = flRowW * (float)ih / (float)iw;
				float yy = y + (flRowH - h) * 0.5f;

				gEngfuncs.pTriAPI->Color4ub(ic, ic, ic, iaRow);	// 亮度和 alpha 按是否当前武器区分
				m_texRow[i]->Bind();
				DrawUtils::Draw2DQuadScaled(x, yy, x + flRowW, yy + h);
			}
		}
	}

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);



	return 1;
}
