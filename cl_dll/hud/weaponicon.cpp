/*
weaponicon.cpp - CF 风格右下角枪显

素材：gfx/vgui/weaponlist/weapon_<武器类名>.tga（256x64，透明底武器剪影）
规则：只在 android_hud 开启 + cl_weaponicon 1 时绘制，此时旧 spr 武器选择列表关闭。
换枪时右上角图标立刻切到新枪并做一次 0.15s 淡入。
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

// 纹理是否真的还能用：换图时引擎会把 GL 纹理槽整体释放，
// 旧的 texnum 不会变 0，但槽里的宽高会被清掉，此时 bind 上去就是黑块
static bool WI_TexOk(const SharedTexture &tex)
{
	return tex && tex->texnum() > 0 && tex->w() > 0 && tex->h() > 0;
}

static void WI_LowerCopy(char *dst, size_t dstSize, const char *src)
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


// "weapon_ak47" -> "AK47"（去掉前缀、ASCII 字母转大写）
static void WI_DisplayName(const char *src, char *dst, size_t dstSize)
{
	if (!src) { if (dstSize) dst[0] = 0; return; }

	if (!strncmp(src, "weapon_", 7))
		src += 7;

	size_t i = 0;
	for (; src[i] && i + 1 < dstSize; ++i)
	{
		char c = src[i];
		if (c >= 'a' && c <= 'z')
			c = (char)(c - 'a' + 'A');
		dst[i] = c;
	}
	dst[i] = 0;
}

// 投掷物：和 ammo.cpp 的 HUD_IsGrenade 用同一套名字
static bool WI_IsGrenadeName(const char *n)
{
	return !strcmp(n, "weapon_hegrenade") || !strcmp(n, "weapon_flashbang")
		|| !strcmp(n, "weapon_smokegrenade");
}

// 副武器（手枪）：挂的槽位是 2 就是手枪；槽位拿不到时按类名兜底
static bool WI_IsPistol(WEAPON *pw, const char *n)
{
	( void )pw;	// 只看类名：槽号不可信（服务端给主武器打的槽位不一定是 1）

	static const char *kPistols[] = {
		"weapon_glock18", "weapon_usp", "weapon_p228", "weapon_deagle",
		"weapon_elite", "weapon_fiveseven", "weapon_anaconda", "weapon_cz75",
		"weapon_57", "weapon_m1911", "weapon_glock", "weapon_usp45"
	};
	for (size_t i = 0; i < sizeof(kPistols) / sizeof(kPistols[0]); ++i)
		if (!strcmp(n, kPistols[i]))
			return true;

	return false;
}

int CHudWeaponIcon::Init(void)
{
	m_iFlags = HUD_ACTIVE | HUD_DRAW;

	m_flBBoxL = 0.08f; m_flBBoxR = 0.68f;
	m_pFont  = CVAR_CREATE("cl_wi_font",  "1.000", FCVAR_ARCHIVE);
	m_pRate  = CVAR_CREATE("cl_wi_rgb_rate", "2.500", FCVAR_ARCHIVE);

	// 和旧列表共用一个开关：cf_weaponlist 1 = 用 tga 枪显，旧 spr 列表不画
	m_iCurId = -1;
	m_szCur[0] = 0;
	m_flShowAt = 0.0f;
	m_iAnimState = 0;
	m_flStateAt = 0.0f;
	m_flAnimA = 0.0f;
	m_flAnimX = -30.0f;
	m_flAnimLast = 0.0f;
	m_bGhost = false;
	m_flGhostA = 0.0f;
	m_flGhostX = -30.0f;
	m_flLastAmmo = -1.0f;
	m_flFontRetry = 0.0f;
	m_flIconRetry = 0.0f;
	m_flHeat = 0.0f;
	m_flGlowUntil = 0.0f;
	m_flLastTime = 0.0f;
	m_iLastLive = -1;
	m_flLastShotAt = -1.0f;
	m_iBurst = 0;
	m_iMaxClip = 0;
	m_flPulse = 0.0f;
	m_iDrawId = -1;
	m_szDraw[0] = 0;

	gHUD.AddHudElem(this);
	return 1;
}

int CHudWeaponIcon::VidInit(void)
{
	m_texIcon.reset();
	m_texFont = R_LoadTextureShared("gfx/vgui/font");	// 资源包自带 ASCII 位图字体（10×10 网格）
	if (!WI_TexOk(m_texFont))
		m_texFont = R_LoadTextureShared("gfx/vgui/weaponlist/font");
	if (m_szCur[0])
	{
		LoadForWeapon(m_szCur);
		WI_DisplayName(m_szCur, m_szDisplay, sizeof(m_szDisplay));
	}
	return 1;
}

void CHudWeaponIcon::Reset(void)
{
	m_texIcon.reset();
	m_iCurId = -1;
	m_szCur[0] = 0;
	m_szDisplay[0] = 0;
	m_flBBoxL = 0.08f;
	m_flBBoxR = 0.68f;
	m_flBBoxT = 0.17f;
	m_flBBoxB = 0.91f;
	m_flShowAt = 0.0f;
	m_iAnimState = 0;
	m_flStateAt = 0.0f;
	m_flAnimA = 0.0f;
	m_flAnimX = -30.0f;
	m_flAnimLast = 0.0f;
	m_bGhost = false;
	m_flGhostA = 0.0f;
	m_flGhostX = -30.0f;
	m_texGhost.reset();
	m_flHeat = 0.0f;
	m_flGlowUntil = 0.0f;
	m_flLastTime = 0.0f;
	m_iLastLive = -1;
	m_flLastShotAt = -1.0f;
	m_iBurst = 0;
	m_iMaxClip = 0;
	m_flPulse = 0.0f;
	m_iDrawId = -1;
	m_szDraw[0] = 0;
}

// 读 tga 的 alpha 通道，求出剪影在画布内的左右边界（tga 是 32bit 未压缩，逐像素扫一遍即可）
static void WI_ScanBBox(const char *path, float *pl, float *pr, float *pt, float *pb)
{
	// 左右扫出来给名字居中，上下扫出来给"贴面板"和"名字贴顶"用。
	*pl = 0.08f;
	*pr = 0.68f;
	*pt = 0.17f;
	*pb = 0.91f;

	int len = 0;
	byte *buf = (byte *)gEngfuncs.COM_LoadFile((char *)path, 5, &len);
	if (!buf || len < 19)
		return;

	int idlen = buf[0];
	if (buf[2] != 2 || buf[16] != 32)		// 只处理未压缩 32bit
		return;

	int w = buf[12] | (buf[13] << 8);
	int h = buf[14] | (buf[15] << 8);
	if (w <= 0 || h <= 0 || (18 + idlen + w * h * 4) > len)
		return;

	byte *d = buf + 18 + idlen;
	int minx = w, maxx = -1;
	int miny = h, maxy = -1;

	for (int y = 0; y < h; y++)
	{
		byte *row = d + (size_t)y * w * 4;
		bool rowHit = false;

		for (int x = 0; x < w; x++)
		{
			if (row[x * 4 + 3] > 12)
			{
				if (x < minx) minx = x;
				if (x > maxx) maxx = x;
				rowHit = true;
			}
		}

		if (rowHit)
		{
			if (y < miny) miny = y;
			if (y > maxy) maxy = y;
		}
	}

	if (maxx >= minx)
	{
		*pl = (float)minx / (float)w;
		*pr = (float)(maxx + 1) / (float)w;
	}

	if (maxy >= miny)
	{
		*pt = (float)miny / (float)h;
		*pb = (float)(maxy + 1) / (float)h;
	}
}

using cl::MCFG_Str;

// 右下角枪显图：名字只认 scripts/weapon_<武器>.txt 的 WeaponIcon（可带/不带 .tga），
// 没写就是没有图（cpp 不给默认文件名）
static void WI_IconName(const char *name, char *out, size_t outSize)
{
	out[0] = 0;
	if (!name || !name[0])
		return;

	const char *pszCfgIcon = MCFG_Str(name, "WeaponIcon", "");
	if (pszCfgIcon && pszCfgIcon[0])
	{
		snprintf(out, outSize, "%s", pszCfgIcon);

		size_t len = strlen(out);
		if (len > 4 && !strcmp(out + len - 4, ".tga"))
			out[len - 4] = 0;
	}
	// 没写就是没有（不再拿类名当文件名）
}

bool CHudWeaponIcon::LoadForWeapon(const char *name)
{
	char path[160];
	char lower[128];
	char icon[128];

	if (!name || !name[0])
		return false;

	WI_IconName(name, icon, sizeof(icon));
	if (!icon[0])
		return false;

	snprintf(path, sizeof(path), "gfx/vgui/weaponlist/%s", icon);
	SharedTexture tex = R_LoadTextureShared(path);

	if (!tex || !tex->valid())
	{
		WI_LowerCopy(lower, sizeof(lower), icon);
		if (strcmp(lower, icon))
		{
			snprintf(path, sizeof(path), "gfx/vgui/weaponlist/%s", lower);
			tex = R_LoadTextureShared(path);
		}
	}

	if (tex && tex->texnum() > 0)
	{
		char tga[176];
		snprintf(tga, sizeof(tga), "%s.tga", path);
		WI_ScanBBox(tga, &m_flBBoxL, &m_flBBoxR, &m_flBBoxT, &m_flBBoxB);
		m_texIcon = tex;
		return true;
	}

	m_texIcon.reset();
	return false;
}

void CHudWeaponIcon::Think(void)
{
	WEAPON *pw = gHUD.m_Ammo.m_pWeapon;

	if (!pw || !pw->szName[0])
		return;

	if (pw->iId != m_iCurId || strcmp(m_szCur, pw->szName))
	{
		// 逆向：切枪一瞬旧图标强制进“淡出”，新图标从左侧入场
		if (WI_TexOk(m_texIcon))
		{
			m_texGhost = m_texIcon;
			m_flGhostA = m_flAnimA;
			m_flGhostX = m_flAnimX;
			m_bGhost = true;
		}
		m_iAnimState = 0;
		m_flStateAt = gHUD.m_flTime;
		m_flAnimA = 0.0f;
		m_flAnimX = -30.0f;

		strncpy(m_szCur, pw->szName, sizeof(m_szCur) - 1);
		m_szCur[sizeof(m_szCur) - 1] = 0;
		m_iCurId = pw->iId;
		LoadForWeapon(m_szCur);
		WI_DisplayName(m_szCur, m_szDisplay, sizeof(m_szDisplay));
		m_flShowAt = gHUD.m_flTime;
		m_flHeat = 0.0f;
		m_flGlowUntil = 0.0f;
		m_iLastLive = -1;
		m_flLastShotAt = -1.0f;
		m_iBurst = 0;
		m_iMaxClip = 0;
		m_flPulse = 0.0f;
	}
}


int CHudWeaponIcon::Draw(float fTime)
{
	// 只在“新 android HUD”模式下接管右下角（android_hud 一开就走 tga 枪显，
	// 不再有开关可切回 1.6 的 spr 精灵）
	if (!gHUD.m_androidhud || !gHUD.m_androidhud->value)
		return 1;

	if (gHUD.m_iHideHUDDisplay & (HIDEHUD_WEAPONS | HIDEHUD_ALL))
		return 1;

	if (g_iUser1)	// 观战/自由视角不画
		return 1;

	// 图标纹理同样可能被换图时的纹理 flush 清掉：重试加载一次
	if (!WI_TexOk(m_texIcon))
	{
		// 发现失效就立刻重载（不等待），换图那一帧之后马上恢复
		if (m_szCur[0])
			LoadForWeapon(m_szCur);
		if (!WI_TexOk(m_texIcon))
			return 1;
	}

	// ===== 出场/消失状态机（逆向：0.25s 入场 → 0.40s 停留 → 0.40s 淡出 → 消失）=====
	if (m_flAnimLast <= 0.0f || m_flAnimLast > gHUD.m_flTime)
		m_flAnimLast = gHUD.m_flTime;
	float dtA = gHUD.m_flTime - m_flAnimLast;
		m_flAnimLast = gHUD.m_flTime;
	if (dtA < 0.0f) dtA = 0.0f;
	if (dtA > 0.1f) dtA = 0.1f;

	float el = gHUD.m_flTime - m_flStateAt;
	if (m_iAnimState == 0 && el >= 0.25f) { m_iAnimState = 1; m_flStateAt += 0.25f; el = gHUD.m_flTime - m_flStateAt; }
	if (m_iAnimState == 1 && el >= 0.40f) { m_iAnimState = 2; m_flStateAt += 0.40f; el = gHUD.m_flTime - m_flStateAt; }
	if (m_iAnimState == 2 && el >= 0.40f) { m_iAnimState = 3; }

	// 一阶跟随 value += dt·k·(target-value)：k 越大越“跟手”
	const float kFollow = 12.0f;
	float tgtA = (m_iAnimState <= 1) ? 255.0f : 0.0f;
	float tgtX = (m_iAnimState <= 1) ? -30.0f : 0.0f;	// vb（×hud_scale 就是 -30·scale）
	m_flAnimA += dtA * kFollow * (tgtA - m_flAnimA);
	if (m_flAnimA < 0.0f) m_flAnimA = 0.0f;
	if (m_flAnimA > 255.0f) m_flAnimA = 255.0f;
	m_flAnimX += dtA * kFollow * (tgtX - m_flAnimX);

	// 残影同步淡出（旧图标：alpha→0、X→0）
	if (m_bGhost)
	{
		m_flGhostA += dtA * kFollow * (0.0f - m_flGhostA);
		m_flGhostX += dtA * kFollow * (0.0f - m_flGhostX);
		if (m_flGhostA < 3.0f)
		{
			m_bGhost = false;
			m_texGhost.reset();
		}
	}

	// 右下角这块是独立武器显示：不参与出场/消失动画，恒定满不透明、位置固定
	float a = 1.0f;

	// 尺寸只跟 hud_scale 走：画布宽 418vb，和 AMMO 面板 352vb
	// 同一套虚拟坐标，绘制时统一 ×hud_scale → 物理宽 = 418 × hud_scale。
	// hud_scale 默认 1 → 418px；调大枪变大，调小枪变小。
	const float kWeaponIconW = 390.0f;	// 画布宽（vb），改这一个数就是改默认大小（418 → 390，缩小约 7%）
	float iw = kWeaponIconW;
	float ih = iw * (64.0f / 256.0f);

	// 右留边改成固定像素（原 cl_wi_x 已删除，控制台不再能调横向位置）
	const float kXPx = 6.0f;

	// 定位口径与 ammo.cpp 的 AMMO 横条一致（pbh=44、y=ScreenHeight-44+6 → 顶边 ScreenHeight-38）。
	// 关键：不能拿「整张 tga 的画布边」去对齐，tga 四周是透明边——
	// 256x64 里枪身实际只占 x21..173、y11..58。按画布边对齐时，那点透明边
	// 会随 hud_scale 一起放大，看起来就是枪身跟弹药面板的距离越调越不对。
	// 这里改成锚「可见枪身的底边」和「可见枪身的右缘」：
	const float kArtRight = 173.0f / 256.0f;	// 枪身右缘（画布 x）
	// 所有武器统一用一个位置：不按每把枪的剪影边界，全部按「画布边界」对齐，
	// 换枪时图的位置不会上下跳。剪影在画布里本身有高低差（M4A1 比 AK 靠上），
	// 这是素材本身差异，不再为每把枪单独补偿。
	const float kAmmoTop  = 38.0f;	// AMMO 面板顶边：ScreenHeight - pbh(44) + 6 = ScreenHeight - 38
	const float kAmmoR    = 10.0f;	// AMMO 面板右缘离屏右 = 10（和 ammo.cpp 的 x 计算保持一致）
	// 纵向间距改用「物理像素」：hud_scale 变只影响大小和横向，这个缝永远是 kGapPx 像素，
	// 不会因为 scale 变大而被拉开（vb 单位会 ×hud_scale，这就是之前"上下跑"的根源）
	// 画布底边相对 AMMO 面板顶边的位置（物理像素）。-2 = 画布底边压进面板 2px。
	// 145 张武器 tga 实测剪影底边中位数在画布 0.891，也就是离画布底还有约 11px，
	// 所以画布压进 2px 时，常见武器（AK/M4A1 = 0.906）的可见底边正好在面板上方 8px。
	// 非近战武器（主武器/副武器/投掷物）：沿用原来的画布定位 + 固定下移，位置保持不变
	const float kGunDropPx = 52.0f;	// 画布底边压到面板顶边下方 52px（和之前一致）
	// 近战武器（刀/僵尸爪）：剪影矮（刀只有 44px 高），按画布算会被压到面板底下，
	// 所以按剪影真实底边贴面板上沿，再单独上移 kMeleeUpPx
	const float kAbovePx   = -14.0f;	// 负数 = 剪影底边压进 AMMO 面板 14px
	const float kMeleeUpPx = 0.0f;	// 不再额外上移，纯贴面板上沿

	// 每把枪的剪影真实上下边界（加载时扫描 tga 得到），扫不到就用兜底值
	float artB = (m_flBBoxB > 0.0f && m_flBBoxB <= 1.0f) ? m_flBBoxB : 0.91f;
	float artT = (m_flBBoxT > 0.0f && m_flBBoxT <= 1.0f) ? m_flBBoxT : 0.17f;

	float fs = ( gHUD.m_flScale > 0.0f ) ? gHUD.m_flScale : 1.0f;	// 物理像素 ↔ vb 的换算
	float x = ScreenWidth - kAmmoR - iw * kArtRight - ( kXPx / fs );
	// 按「剪影真实底边」定位，不是画布底边：刀这类剪影在画布下方留白很多
	// (weapon_knife.tga 内容只到 48/64)，按画布算会被顶出屏幕或压到面板底下。
	bool bMelee = strstr(m_szCur, "knife") || strstr(m_szCur, "melee") || strstr(m_szCur, "zombi");

	float panelTop = ScreenHeight - kAmmoTop;
	float y;

	if (bMelee)
		y = panelTop - ( kAbovePx / fs ) - ih * artB - ( kMeleeUpPx / fs );
	else
		y = panelTop + ( kGunDropPx / fs ) - ih;


	int ia = (int)(255.0f * a);

	// ===== 点亮（RGB）======
	// 主武器：按住开火越久越亮，绿(0) -> 黄(0.5) -> 红(1)；松手快速褪回白色
	// 副武器（手枪，点射）：每次开枪只闪一下绿
	// 投掷物：只有真的扔出去那一刻闪一下绿
	WEAPON *pwc = gHUD.m_Ammo.m_pWeapon;
	const bool bGren = WI_IsGrenadeName(m_szCur);
	const bool bPistol = !bMelee && !bGren && WI_IsPistol(pwc, m_szCur);
	const bool bPrimary = !bMelee && !bGren && !bPistol;

	if (m_flLastTime <= 0.0f)
		m_flLastTime = gHUD.m_flTime;
	float dt = gHUD.m_flTime - m_flLastTime;
	if (dt < 0.0f) dt = 0.0f;
	if (dt > 0.15f) dt = 0.15f;
	m_flLastTime = gHUD.m_flTime;

	// 切枪那一刻：上一把枪的弹数和这一把本来就不一样，
	// 如果照常比较就会被当成「打了一枪」→ 无端闪一下。
	// 所以切枪当帧直接重置状态，并且这一帧不做开火判定。
	bool bFreshWeapon = false;
	if (pwc && (pwc->iId != m_iDrawId || strcmp(m_szDraw, pwc->szName)))
	{
		m_iDrawId = pwc->iId;
		strncpy(m_szDraw, pwc->szName, sizeof(m_szDraw) - 1);
		m_szDraw[sizeof(m_szDraw) - 1] = 0;
		m_iLastLive = -1;
		m_flPulse = 0.0f;
		m_flHeat = 0.0f;
		m_flGlowUntil = 0.0f;
		m_flLastShotAt = -1.0f;
		m_iBurst = 0;
		m_iMaxClip = 0;
		bFreshWeapon = true;
	}

	// 弹数掉了 = 打出一枪 / 扔出一颗
	int iLive = 0;
	if (pwc)
	{
		iLive = gWR.CountAmmo(pwc->iAmmoType);
		if (pwc->iClip > 0)
			iLive += pwc->iClip;
	}
	// 每打出一颗子弹（弹数真的减了）才算开火
	const bool bAmmoDown = (!bFreshWeapon && m_iLastLive >= 0 && iLive < m_iLastLive);

	if (bPrimary)
	{
		// 弹夹容量：换枪时按当时弹数起步，之后每次装填（弹数变多）都往上修
		int iClipNow = (pwc && pwc->iClip > 0) ? pwc->iClip : 0;
		if (iClipNow > m_iMaxClip)
			m_iMaxClip = iClipNow;

		// 一连串连发里打掉弹夹的几成，就亮到第几档：
		// 0~1/3 绿、1/3~2/3 黄、2/3 以上红。
		// 断连发（两发间隔超过 0.35s）重新从头算，所以单点只会闪一下绿。
		if (bAmmoDown)
		{
			if (m_flLastShotAt < 0.0f || gHUD.m_flTime - m_flLastShotAt > 0.35f)
				m_iBurst = 0;

			m_iBurst += (m_iLastLive - iLive);
			m_flLastShotAt = gHUD.m_flTime;
		}
		else if (m_flLastShotAt >= 0.0f && gHUD.m_flTime - m_flLastShotAt > 0.35f)
		{
			m_iBurst = 0;
		}

		int iCap = (m_iMaxClip > 0) ? m_iMaxClip : 30;
		float heat = (iCap > 0) ? ((float)m_iBurst / (float)iCap) : 0.0f;
		if (heat < 0.0f) heat = 0.0f;
		if (heat > 1.0f) heat = 1.0f;

		// 档位（颜色）当帧到位，不再随着时间慢慢推
		m_flHeat = heat;

		// 「闪一下」由每发子弹单独触发：打出当帧脉冲拉到 1，0.1 秒衰减到 0。
		// 连发时每发都会重新拉满，所以看起来就是一直在闪；单点就是一枪一灭。
		if (bAmmoDown)
			m_flPulse = 1.0f;
	}
	else
	{
		m_flHeat = 0.0f;
		m_flLastShotAt = -1.0f;
		m_iBurst = 0;
	}

	if (bAmmoDown)
	{
		if (bGren || bPistol)
			m_flGlowUntil = gHUD.m_flTime + 0.10f;
	}
	m_iLastLive = iLive;

	const float kFlashTime = 0.1f;	// 一次闪光的长度
	if (m_flPulse > 0.0f)
	{
		m_flPulse -= dt / kFlashTime;
		if (m_flPulse < 0.0f) m_flPulse = 0.0f;
	}

	float tr = 255.0f, tg = 255.0f, tb = 255.0f;

	if (m_flGlowUntil > gHUD.m_flTime)
	{
		tr = 40.0f; tg = 255.0f; tb = 70.0f;	// 纯绿
	}

	if (m_flHeat > 0.0f)
	{
		// 满弹夹（100% = 最大弹夹容量）对应最高档：
		// 0~50% 绿->黄，50%~100% 黄->红，打空弹夹正好到红
		float k = m_flHeat * 2.0f;
		if (k <= 1.0f)
		{
			tr = 40.0f + (255.0f - 40.0f) * k;		// 绿 -> 黄
			tg = 255.0f - (255.0f - 235.0f) * k;
			tb = 70.0f * (1.0f - k) + 80.0f * k;
		}
		else if (k <= 2.0f)
		{
			float k2 = k - 1.0f;
			tr = 255.0f;							// 黄 -> 红
			tg = 235.0f - (235.0f - 55.0f) * k2;
			tb = 80.0f * (1.0f - k2) + 45.0f * k2;
		}
		else
		{
			tr = 255.0f; tg = 55.0f; tb = 45.0f;	// 红
		}
	}

	// 闪光强度：主武器每发一个脉冲；手枪/投掷物用绿闪剩余比例
	float flash = 0.0f;
	if (bPrimary)
	{
		flash = m_flPulse;
	}
	else if (m_flGlowUntil > gHUD.m_flTime)
	{
		flash = (m_flGlowUntil - gHUD.m_flTime) / kFlashTime;
		if (flash > 1.0f) flash = 1.0f;
	}

	// 底层永远按原样画（白色乘色 = 素材原色）：枪身的高光、描边、
	// 明暗过渡都不动，只在上面叠一层加色，所以「边缘」不会被染上颜色。
	// 残影（上一把枪）先画在最下面
	// 换枪残影属于动画表现，独立武器显示不做
	float drawX = x;

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
	gEngfuncs.pTriAPI->Color4ub(ia, ia, ia, ia);
	m_texIcon->Bind();
	DrawUtils::Draw2DQuadScaled(drawX, y, drawX + iw, y + ih);

	// 闪的时候只加光：加色模式不会覆盖素材，只会把颜色加到亮部上，
	// 暗边/描边几乎不受影响，轮廓保持原样
	if (flash > 0.0f)
	{
		// ⼀次加色不够亮（素材本身是中灰，加一层只提了一点点），
		// 同一层多叠两遍把亮度堆上去；加色不覆盖素材，边缘依旧不变色
		gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
		gEngfuncs.pTriAPI->Color4ub((int)tr, (int)tg, (int)tb, (int)(255.0f * flash));
		m_texIcon->Bind();
		for (int k = 0; k < 2; ++k)
			DrawUtils::Draw2DQuadScaled(drawX, y, drawX + iw, y + ih);
	}

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);

	// 武器名：用资源包自带的 gfx/vgui/font.tga（CSO 风格 ASCII 位图字体）
	if (m_szDisplay[0])
	{
		// 重新开局/换图后引擎会清纹理缓存，缓存的字体句柄可能失效：
		// 这里每 0.5s 重试一次，拿不到就整段不画（绝不画黑块）
		if (!WI_TexOk(m_texFont))
		{
			// 失效即重载，不做时间节流
			m_texFont = R_LoadTextureShared("gfx/vgui/font");
			if (!WI_TexOk(m_texFont))
				m_texFont = R_LoadTextureShared("gfx/vgui/weaponlist/font");
		}

		if (WI_TexOk(m_texFont))
		{
			float fnt = (m_pFont && m_pFont->value > 0.0f) ? m_pFont->value : 1.0f;
			if (fnt < 0.2f) fnt = 0.2f;
			if (fnt > 4.0f) fnt = 4.0f;

			// font.tga = 10 列 × 10 行，格子 80.8 × 128.8
			// 排布从 '!' 起：首行 9 个（! 到 )），其后每行 10 个，'z'~'~' 位于最后一行
			const int COLS = 10, ROWS = 10;
			float H   = ih * 0.28f * fnt;		// 字高（vb）
			float cw  = H * 0.72f;				// 格子宽（80.8/128.8）
			float adv = cw * 0.78f;				// 字间距

			int len = 0;
			for (const char *c = m_szDisplay; *c; ++c)
				if (*c > 32) len++;

			// 居中基准取「枪身」在画布里的实际范围（tga 左右有大量透明边），
			// 再按真实串宽（末字只占 cw 不占 adv）算起点，字距才均匀
			float totalW = adv * (len > 0 ? len - 1 : 0) + cw;
			// 横向：按 CF 参考图，名字落在剪影宽度约 30% 处（枪身中前段），
			// 不再跟着每把枪的 bbox 居中，换枪时名字不会左右乱跳
			float cx = drawX + iw * 0.30f;
			float gx = cx - totalW * 0.5f;
			// 名字跟着「枪身顶边」（第 11/64 行）走，而不是画布顶边，
			// 这样 hud_scale 变化时字与枪的相对间距不变
			// 纵向：所有武器统一位置——用 AMMO 面板顶边 + 固定画布高比例做基准，
			// 不再跟着每把枪的剪影顶边（artT）走，换任何武器名字都在同一高度
			float gy = panelTop - ih * 0.55f - H;

			gEngfuncs.pTriAPI->RenderMode(kRenderTransAlpha);
			gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
			m_texFont->Bind();

			for (const char *c = m_szDisplay; *c; ++c)
			{
				char ch = *c;
				if (ch <= 32 || ch > 126) { gx += adv; continue; }

				int k = (int)ch - 33, row, col;
				if (k < 9) { row = 0; col = k; }
				else { int r = k - 9; row = 1 + r / COLS; col = r % COLS; }

				float u0 = (float)col / COLS, u1 = (float)(col + 1) / COLS;
				float v0 = (float)row / ROWS, v1 = (float)(row + 1) / ROWS;

				float qx1 = gx * fs, qy1 = gy * fs;
				float qx2 = (gx + cw) * fs, qy2 = (gy + H) * fs;

				gEngfuncs.pTriAPI->Begin(TRI_QUADS);
				gEngfuncs.pTriAPI->TexCoord2f(u0, v0); gEngfuncs.pTriAPI->Vertex3f(qx1, qy1, 0);
				gEngfuncs.pTriAPI->TexCoord2f(u0, v1); gEngfuncs.pTriAPI->Vertex3f(qx1, qy2, 0);
				gEngfuncs.pTriAPI->TexCoord2f(u1, v1); gEngfuncs.pTriAPI->Vertex3f(qx2, qy2, 0);
				gEngfuncs.pTriAPI->TexCoord2f(u1, v0); gEngfuncs.pTriAPI->Vertex3f(qx2, qy1, 0);
				gEngfuncs.pTriAPI->End();

				gx += adv;
			}
			gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
		}
	}

	return 1;
}
