/*
Loadout.cpp -- CrossFire-style armory shell + 7 backpacks weapon equip page

Page 1 (HOME, opened from the Customize entry):
	inven_bg plate, GNB top bar (gacha / inventory / shop / point mall),
	section bar, backpack buttons, equipped showcase, 7 loadout cards.

Page 2 (GRID, opened by the 个人仓库 tab or by tapping a card):
	2x4 cells with buy-picture icons, category tabs, stock map-list scrolling.

Every pixel here comes from gfx/shell/armory/*.tga (800x600 CrossFire set).
*/

#include "Framework.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "Action.h"
#include "Scissor.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <string>
#include <map>
#ifndef _WIN32
#include <dirent.h>
#endif

#define ARRSIZE( a )	( (int)( sizeof( a ) / sizeof( a[0] ) ) )

#define ART_BG			"gfx/shell/armory/UI_Character_Uniform/InvenBG.tga"
#define ART_BOX			"gfx/shell/armory/Box1.tga"
#define ART_BOX_SEL		"gfx/shell/armory/Box3.tga"
#define ART_THUMB		"gfx/shell/armory/LargeScrollbarUp.tga"
#define ART_SECTION_W	"gfx/shell/armory/WeaponTabIn.tga"
#define ART_SECTION_CH	"gfx/shell/armory/CharTabIn.tga"
#define ART_SECTION_IT	"gfx/shell/armory/ItemTabIn.tga"
// 道具页三个二级页签：功能道具 / 名片 / 喷漆（UI_Shop2 里的一整套 75/62x25 按钮）
// 用回原版 UI_Shop2 那一整套按钮 tga（ItemFuncTab* / ItemNameCardTab* / ItemSprayTab*），
// 设备资源包里的同名图会被优先读到，想换风格直接替换那 9 张即可
#define ART_ITFUNC_UP	"gfx/shell/armory/UI_Shop2/ItemFuncTabUp.tga"
#define ART_ITFUNC_F	"gfx/shell/armory/UI_Shop2/ItemFuncTabFocus.tga"
#define ART_ITFUNC_D	"gfx/shell/armory/UI_Shop2/ItemFuncTabDown.tga"
#define ART_ITCARD_UP	"gfx/shell/armory/UI_Shop2/ItemNameCardTabUp.tga"
#define ART_ITCARD_F	"gfx/shell/armory/UI_Shop2/ItemNameCardTabFocus.tga"
#define ART_ITCARD_D	"gfx/shell/armory/UI_Shop2/ItemNameCardTabDown.tga"
#define ART_ITSPRAY_UP	"gfx/shell/armory/UI_Shop2/ItemSprayTabUp.tga"
#define ART_ITSPRAY_F	"gfx/shell/armory/UI_Shop2/ItemSprayTabFocus.tga"
#define ART_ITSPRAY_D	"gfx/shell/armory/UI_Shop2/ItemSprayTabDown.tga"
#define ART_LEFTTAB		"gfx/shell/armory/WeaponLeftTab.tga"
#define ART_UNEQ_UP		"gfx/shell/armory/ExtractUp.tga"
#define ART_UNEQ_FOCUS	"gfx/shell/armory/ExtractFocus.tga"
#define ART_UNEQ_DOWN	"gfx/shell/armory/ExtractDown.tga"

// ---------- geometry (1024x768 virtual space, art was drawn for 800x600)
// GNB 素材原生 101x36，按 800x600 -> 1024x768 的 1.28 倍应为 129x46；
// 之前写死 114x41 导致按钮被整体缩小。四个按钮紧密排列，右缘 842 正好接上 topIcon。
// 按 InvenBG.tga(800x600) 顶栏槽位模板匹配(NCC>0.96)：x=250/349/448/547, y=12, 槽 101x36
// 虚拟坐标 = 底图像素 x 1.28，相邻按钮重叠 2px，故 GNB_GAP=-2
#define GNB_Y			15
#define GNB_X			320
#define GNB_W			129
#define GNB_H			46
#define GNB_GAP			-2

#define SECTION_X		348
#define SECTION_Y		154
#define SECTION_W		640
#define SECTION_H		74

// 子页签画在分区条的金属横条上（原生 62/75x25，按 510->616 放大）
#define TAB_Y			195
#define TAB_H			25

#define GRID_X			348
#define GRID_Y			240
#define GRID_W			611
#define GRID_H			514
#define GRID_COLS		2
#define GRID_VIS_ROWS	5
#define MAX_CELLS		192
#define CELL_GX			15
#define CELL_GY			6
#define SB_W			19
#define SB_ARROW		19
// 以 CF 参考图(1024x768)右侧滚动条实测：滑块与黑轨道同一竖带，
// 右缘在底图 x=784（参考图 1004），会盖住底图 780 那条亮柱；
// 网格右缘 984，故滚动条右移 19（右缘 1003 虚拟 = 底图 784）。
// 只动滚动条（轨道/滑块/箭头/命中），不改卡片宽度
#define SB_DX			16	// 从 19 左移 3（约 2.3 底图像素），右缘=底图 781
// CF 参考图下箭头底在 y=726（虚拟 1024x768 同尺度），而网格底是 754，
// 所以下箭头要上移 28，滑块行程同步缩短 28，否则滑块会滑出凹槽
#define SB_DY			-28

#define BAG_Y			305	// 横条 301~342 内居中
#define BAG_W			32	// 官方按钮宽 ≈ 面板 8.3%
#define BAG_H			27	// 官方按钮高 ≈ 横条高 72%
#define BAG_X0			55	// 数字行起点
#define BAG_DX			31

// equipped showcase slots (photo windows inside inven_bg)
#define EQ_X			26
#define EQ_Y			344
#define EQ_W			294
#define EQ_H			102
#define EQ_DY			103
// 雷位：按 InvenBG 里三个照片窗实测（art 33..79 / 109..155 / 185..231，y 519..542）
// 换算到虚拟空间（×1.28）：42 / 140 / 237，60x31，y=664
#define GS_X0			42
#define GS_X1			140
#define GS_X2			237
#define GS_W			60
#define GS_H			31
#define GS_Y			664

static const char *g_szPrimaryNames[] =
{
	"NONE", "M4A1", "AWP"
};
static const char *g_szPrimaryValues[] =
{
	"", "weapon_m4a1", "weapon_awp"
};

static const char *g_szSecondaryNames[] =
{
	"NONE", "DEAGLE"
};
static const char *g_szSecondaryValues[] =
{
	"", "weapon_deagle"
};

static const char *g_szKnifeNames[] = { "KNIFE" };
static const char *g_szKnifeValues[] = { "weapon_knife" };

static const char *g_szGrenadeNames[] = { "NONE", "HE", "FLASH", "SMOKE" };
static const char *g_szGrenadeValues[] = { "", "weapon_hegrenade", "weapon_flashbang", "weapon_smokegrenade" };

static const char *g_szArmorNames[] = { "NONE", "KEVLAR", "KEVLAR+HELMET" };
static const char *g_szArmorValues[] = { "0", "1", "2" };

struct SlotDef
{
	const char *suffix;
	const char *label;
	const char **names;
	const char **values;
	int count;
};

static SlotDef g_Slots[7] =
{
	{ "primary",   "PRIMARY",   g_szPrimaryNames,   g_szPrimaryValues,   ARRSIZE( g_szPrimaryNames ) },
	{ "secondary", "SECONDARY", g_szSecondaryNames, g_szSecondaryValues, ARRSIZE( g_szSecondaryNames ) },
	{ "knife",     "KNIFE",     g_szKnifeNames,     g_szKnifeValues,     ARRSIZE( g_szKnifeNames ) },
	{ "g1",        "GRENADE 1", g_szGrenadeNames,   g_szGrenadeValues,   ARRSIZE( g_szGrenadeNames ) },
	{ "g2",        "GRENADE 2", g_szGrenadeNames,   g_szGrenadeValues,   ARRSIZE( g_szGrenadeNames ) },
	{ "g3",        "GRENADE 3", g_szGrenadeNames,   g_szGrenadeValues,   ARRSIZE( g_szGrenadeNames ) },
	{ "armor",     "ARMOR",     g_szArmorNames,     g_szArmorValues,     ARRSIZE( g_szArmorNames ) },
};

// ---------------------------------------------------------------------------
// 仓库列表：除了上面写死的这几把，再把 scripts/weapon_*.txt 扫一遍加进来
// （加武器 = 放一份 txt，Slot/Position/DisplayName 决定它出现在哪一栏）
// ---------------------------------------------------------------------------
#define ARM_SLOT_MAX	32

static const char *s_slotNames[7][ARM_SLOT_MAX];
static const char *s_slotVals[7][ARM_SLOT_MAX];
static int s_slotCount[7];
static char s_slotNameText[7][ARM_SLOT_MAX][28];
static char s_slotValText[7][ARM_SLOT_MAX][28];

static const char *ArmoryCfgValue( const char *pszWeaponFile, const char *pszKey );

static void ArmoryPushSlot( int slot, const char *pszValue, const char *pszName )
{
	if( slot < 0 || slot >= 7 )
		return;

	if( s_slotCount[slot] >= ARM_SLOT_MAX )
		return;

	// 值重复（大小写不敏感）就不再加
	for( int i = 0; i < s_slotCount[slot]; i++ )
	{
		if( s_slotVals[slot][i] && !stricmp( s_slotVals[slot][i], pszValue ) )
			return;
	}

	int idx = s_slotCount[slot];

	snprintf( s_slotNameText[slot][idx], sizeof( s_slotNameText[slot][idx] ), "%s",
	          pszName && pszName[0] ? pszName : pszValue );
	snprintf( s_slotValText[slot][idx], sizeof( s_slotValText[slot][idx] ), "%s", pszValue );
	s_slotNames[slot][idx] = s_slotNameText[slot][idx];
	s_slotVals[slot][idx] = s_slotValText[slot][idx];
	s_slotCount[slot]++;
}

static void ArmoryBuildSlotLists( void )
{
	static bool bBuilt = false;

	if( bBuilt )
		return;

	bBuilt = true;

	// 先把写死的基础项铺进去（这几把是编译类，扫目录扫不到 pak 里的 txt）
	ArmoryPushSlot( 0, "", "NONE" );
	ArmoryPushSlot( 0, "weapon_m4a1", "M4A1" );
	ArmoryPushSlot( 0, "weapon_awp", "AWP" );
	ArmoryPushSlot( 1, "", "NONE" );
	ArmoryPushSlot( 1, "weapon_deagle", "DEAGLE" );
	ArmoryPushSlot( 2, "weapon_knife", "KNIFE" );
	ArmoryPushSlot( 3, "", "NONE" );
	ArmoryPushSlot( 3, "weapon_hegrenade", "HE" );
	ArmoryPushSlot( 3, "weapon_flashbang", "FLASH" );
	ArmoryPushSlot( 3, "weapon_smokegrenade", "SMOKE" );
	ArmoryPushSlot( 4, "", "NONE" );
	ArmoryPushSlot( 4, "weapon_hegrenade", "HE" );
	ArmoryPushSlot( 4, "weapon_flashbang", "FLASH" );
	ArmoryPushSlot( 4, "weapon_smokegrenade", "SMOKE" );
	ArmoryPushSlot( 5, "", "NONE" );
	ArmoryPushSlot( 5, "weapon_hegrenade", "HE" );
	ArmoryPushSlot( 5, "weapon_flashbang", "FLASH" );
	ArmoryPushSlot( 5, "weapon_smokegrenade", "SMOKE" );
	ArmoryPushSlot( 6, "0", "NONE" );
	ArmoryPushSlot( 6, "1", "KEVLAR" );
	ArmoryPushSlot( 6, "2", "KEVLAR+HELMET" );

	// 再扫 scripts 目录里的 weapon_*.txt
	char szDirHome1[256], szDirHome2[256];
	const char *dirs[4];
	int dirCount = 0;
	const char *pszHome = getenv( "HOME" );

	if( pszHome && pszHome[0] )
	{
		snprintf( szDirHome1, sizeof( szDirHome1 ), "%s/Documents/CSMoE-Full/csmoe/scripts", pszHome );
		snprintf( szDirHome2, sizeof( szDirHome2 ), "%s/Documents/CSMoE/csmoe/scripts", pszHome );
		dirs[dirCount++] = szDirHome1;
		dirs[dirCount++] = szDirHome2;
	}

	dirs[dirCount++] = "scripts";
	dirs[dirCount++] = "csmoe/scripts";

	for( int d = 0; d < dirCount; d++ )
	{
		DIR *dir = opendir( dirs[d] );

		if( !dir )
			continue;

		struct dirent *ent;

		while( ( ent = readdir( dir ) ) != NULL )
		{
			const char *pszFile = ent->d_name;
			size_t iLen = strlen( pszFile );

			if( iLen < 4 || stricmp( pszFile + iLen - 4, ".txt" ) )
				continue;

			if( strnicmp( pszFile, "weapon_", 7 ) != 0 )
				continue;

			char szName[64];
			snprintf( szName, sizeof( szName ), "%.*s", (int)( iLen - 4 ), pszFile );

			const char *pszSlot = ArmoryCfgValue( szName, "Slot" );

			if( !pszSlot || !pszSlot[0] )
				continue;

			int slot = atoi( pszSlot );

			if( slot < 0 || slot > 3 )
				continue;	// 只扫主/副/近战/投掷物四栏

			const char *pszDisp = ArmoryCfgValue( szName, "DisplayName" );

			char szDisp[28];

			if( pszDisp && pszDisp[0] )
			{
				snprintf( szDisp, sizeof( szDisp ), "%s", pszDisp );
			}
			else
			{
				// 没写 DisplayName：用文件名的后半段，转大写
				const char *p = szName;
				if( !strnicmp( p, "weapon_", 7 ) ) p += 7;
				else if( !strnicmp( p, "knife_", 6 ) ) p += 6;

				int n = 0;
				for( ; p[n] && n + 1 < (int)sizeof( szDisp ); n++ )
					szDisp[n] = (char)toupper( p[n] );

				szDisp[n] = 0;
			}

			ArmoryPushSlot( slot, szName, szDisp );

			if( slot == 3 )
			{
				// 投掷物三栏共用同一份列表
				ArmoryPushSlot( 4, szName, szDisp );
				ArmoryPushSlot( 5, szName, szDisp );
			}
		}

		closedir( dir );
	}

	for( int i = 0; i < 7; i++ )
	{
		g_Slots[i].names = s_slotNames[i];
		g_Slots[i].values = s_slotVals[i];
		g_Slots[i].count = s_slotCount[i];
	}
}

// 名片页用的底图：gfx/shell/armory/item/ 下这一整套 113x58 名片小卡图
// （NameCard/ 里那套 256x29 长条是房间界面 BOT 名单用的铭牌，不要混用）
static const char *g_szNameCards[] =
{
	"NameCard1.tga",
	"NameCard2.tga",
	"NameCard3.tga",
	"NameCard4.tga",
	"NameCard5.tga",
	"NameCard6.tga",
	"NameCard7.tga",
	"NameCard8.tga",
	"NameCard9.tga",
	"NameCard10.tga",
	"NameCard11.tga",
	"NameCard12.tga",
	"NameCard13.tga",
	"NameCard14.tga",
	"NameCard15.tga",
	"NameCard16.tga",
	"NameCard17.tga",
	"NameCard18.tga",
	"NameCard19.tga",
	"NameCard20.tga",
	"NameCard21.tga",
	"NameCard22.tga",
	"NameCard23.tga",
	"NameCard24.tga",
	"NameCard25.tga",
	"NameCard26.tga",
	"NameCard27.tga",
	"NameCard28.tga",
	"NameCard29.tga",
	"NameCard30.tga",
	"NameCard31.tga",
	"NameCard32.tga",
	"NameCard33.tga",
	"NameCard34.tga",
	"NameCard35.tga",
	"NameCard36.tga",
	"NameCard37.tga",
	"NameCard38.tga",
	"NameCard39.tga",
	"NameCard40.tga",
	"NameCard41.tga",
	"NameCard42.tga",
	"NameCard43.tga",
	"NameCard44.tga",
	"NameCard45.tga",
	"NameCard46.tga",
	"namecard47.tga",
	"namecard48.tga",
	"namecard49.tga",
	"namecard50.tga",
	"namecard51.tga",
	"namecard54.tga",
	"namecard55.tga",
	"namecard56.tga",
	"namecard57.tga",
	"namecard58.tga",
	"namecard59.tga",
	"namecard60.tga",
	"namecard61.tga",
	"namecard62.tga",
	"namecard63.tga",
	"namecard64.tga",
	"namecard65.tga",
	"namecard66.tga",
	"namecard67.tga",
	"namecard68.tga",
	"namecard69.tga",
	"namecard70.tga",
	"namecard71.tga",
	"namecard72.tga",
	"namecard73.tga",
	"namecard74.tga",
	"namecard75.tga",
	"namecard76.tga",
	"namecard77.tga",
	"namecard78.tga",
	"namecard79.tga",
	"namecard80.tga",
	"namecard81.tga",
	"namecard97.tga",
	"namecard98.tga",
	"namecard99.tga",
	"namecard100.tga",
	"namecard101.tga",
	"namecard102.tga",
	"namecard104.tga",
	"namecard105.tga",
	"namecard112.tga",
	"namecard113.tga",
	"namecard114.tga",
	"namecard115.tga",
	"namecard116.tga",
	"namecard117.tga",
	"namecard118.tga",
	"namecard119.tga",
	"namecard120.tga",
	"namecard121.tga",
	"namecard123.tga",
	"namecard124.tga",
	"namecard126.tga",
	"namecard127.tga",
	"namecard128.tga",
	"namecard137.tga",
	"namecard153.tga",
	"namecard154.tga",
	"namecard155.tga",
	"namecard156.tga",
	"namecard157.tga",
	"namecard158.tga",
	"namecard159.tga",
	"namecard160.tga",
};

static int IndexOfValue( const char **values, int count, const char *value )
{
	if( !value ) return 0;

	for( int i = 0; i < count; i++ )
	{
		if( !stricmp( values[i], value ) )
			return i;
	}

	return 0;
}

// 统一武器图标显示尺寸：武器网格与左侧装备槽（EQ_W*0.55 x EQ_H 照片窗）
// 使用同一缩放，同一把武器在两处显示的像素大小一致
static Size ArmoryIconSize( HIMAGE hPic )
{
	Size picSize = EngFuncs::PIC_Size( hPic );
	float innerW = EQ_W * 0.55f * uiStatic.scaleX;
	float innerH = EQ_H * uiStatic.scaleY;
	float scale = innerW / (float)picSize.w;

	if( picSize.h * scale > innerH )
		scale = innerH / (float)picSize.h;

	return picSize * scale;
}

static void BuildKey( char *out, int size, int bp, const char *suffix )
{
	snprintf( out, size, "cl_bp%d_%s", bp, suffix );
}

// 从 scripts/weapon_<类名>.txt 读一个键（仓库 UI 用；只读一次，结果缓存）
// cpp 不写默认图名：txt 没写就是没有图
static const char *ArmoryCfgValue( const char *pszWeaponFile, const char *pszKey )
{
	static std::map<std::string, std::string> s_Cache;
	static const std::string s_Empty;

	if( !pszWeaponFile || !pszWeaponFile[0] || !pszKey || !pszKey[0] )
		return s_Empty.c_str();

	char szTag[160];
	snprintf( szTag, sizeof( szTag ), "%s/%s", pszWeaponFile, pszKey );
	std::string tag = szTag;

	std::map<std::string, std::string>::iterator it = s_Cache.find( tag );
	if( it != s_Cache.end() )
		return it->second.c_str();

	char szFile[160];
	snprintf( szFile, sizeof( szFile ), "scripts/%s.txt", pszWeaponFile );

	std::string value;
	char *pszBuf = (char *)EngFuncs::COM_LoadFile( szFile, NULL );
	if( pszBuf )
	{
		char *p = pszBuf;
		while( p && *p )
		{
			// 一行
			char *pszLine = p;
			char *pszNext = strchr( p, '\n' );
			if( pszNext )
			{
				*pszNext = 0;
				p = pszNext + 1;
			}
			else
			{
				p = NULL;
			}

			// 行尾注释
			char *pszComment = strstr( pszLine, "//" );
			if( pszComment )
				*pszComment = 0;

			char *pszColon = strchr( pszLine, ':' );
			if( !pszColon )
				continue;

			*pszColon = 0;

			// trim key
			char *k = pszLine;
			while( *k == ' ' || *k == '\t' ) ++k;
			char *kEnd = k + strlen( k );
			while( kEnd > k && ( kEnd[-1] == ' ' || kEnd[-1] == '\t' || kEnd[-1] == '\r' ) ) --kEnd;
			*kEnd = 0;

			if( stricmp( k, pszKey ) != 0 )
				continue;

			char *val = pszColon + 1;
			while( *val == ' ' || *val == '\t' ) ++val;
			char *vEnd = val + strlen( val );
			while( vEnd > val && ( vEnd[-1] == ' ' || vEnd[-1] == '\t' || vEnd[-1] == '\r' ) ) --vEnd;
			*vEnd = 0;

			value = val;
			break;
		}

		EngFuncs::COM_FreeFile( pszBuf );
	}

	s_Cache[tag] = value;
	return s_Cache[tag].c_str();
}

// weapon icon (buy picture) or armor picture
static void BuildIcon( char *out, int size, int slot, int value )
{
	out[0] = 0;

	if( slot == 6 )
	{
		// 道具页护甲用 CF 仓库 item 里那两张成品图（113x58），不再用 buy 菜单小图标
		if( value == 1 ) Q_strncpy( out, "gfx/shell/armory/item/Bodyarmor.tga", size );
		else if( value == 2 ) Q_strncpy( out, "gfx/shell/armory/item/helmet.tga", size );
		return;
	}

	const char *v = g_Slots[slot].values[value];

	if( !v || !v[0] )
		return;

	// 仓库里的武器图名只认 scripts/weapon_<类名>.txt 的 ArmoryIcon（可带/不带 .tga）
	const char *pszIcon = ArmoryCfgValue( v, "ArmoryIcon" );
	if( !pszIcon || !pszIcon[0] )
		return;	// 没写就是没有图

	char szIcon[96];
	Q_strncpy( szIcon, pszIcon, sizeof( szIcon ) );
	int iLen = (int)strlen( szIcon );
	if( iLen > 4 && !stricmp( szIcon + iLen - 4, ".tga" ) )
		szIcon[iLen - 4] = 0;

	snprintf( out, size, "gfx/vgui/weaponbuy/%s.tga", szIcon );
}

// 当前预览用哪个背包（首页和装备页共用）
static int g_iArmoryBp = 1;

// 指定背包（cl_bpN_xxx）的槽位值：房间内切换背包 1..7 时要读对应背包的装备
static int SlotValueBag( int bp, int slot )
{
	char key[64];

	if( bp < 1 || bp > 7 ) bp = 1;
	BuildKey( key, sizeof( key ), bp, g_Slots[slot].suffix );

	return IndexOfValue( g_Slots[slot].values, g_Slots[slot].count, EngFuncs::GetCvarString( key ) );
}

static int SlotValue( int slot )
{
	char key[64];
	BuildKey( key, sizeof( key ), g_iArmoryBp, g_Slots[slot].suffix );

	return IndexOfValue( g_Slots[slot].values, g_Slots[slot].count, EngFuncs::GetCvarString( key ) );
}

static void ArmorySlotIcon( int slot, char *out, int size )
{
	int v = SlotValue( slot );

	out[0] = 0;
	BuildIcon( out, size, slot, v );
}

class CMenuArmory;
static CMenuArmory *g_pArmory = NULL;

// 列表悬停高亮闸门：切界面时记录光标位置，光标真正移动后才允许画悬停高亮，
// 避免「还没选择、光标停在按钮/上次位置」时就冒出 ListEffect.tga
// 创建房间/快速加入面板盖在列表上时：列表不响应悬停、不响应拖动滚行
static bool g_bModalPanel = false;

static bool g_bHoverArmed = false;
static int  g_iHoverArmX = 0, g_iHoverArmY = 0;

static void HoverArmReset()
{
	g_bHoverArmed = false;
	g_iHoverArmX = uiStatic.cursorX;
	g_iHoverArmY = uiStatic.cursorY;
}

static void HoverArmUpdate()
{
	if( g_bHoverArmed ) return;
	int dx = uiStatic.cursorX - g_iHoverArmX;
	int dy = uiStatic.cursorY - g_iHoverArmY;
	if( dx < 0 ) dx = -dx;
	if( dy < 0 ) dy = -dy;
	if( dx > 2 || dy > 2 ) g_bHoverArmed = true;
}

static void ArmoryEquip( int cellIndex );
static void ArmoryCard( int cardIndex );
static void ArmorySection( int sec );
static void ArmoryUnequip( int slot );
static void ArmoryRepair( int cell );
static void ArmoryUnequip( int slot );
static void ArmoryCharPick( int i, int side );
static void ArmoryCharDestroy( int i );

// ------------------------------------------------------------ left tab strip (背包 / 角色)
// 左侧面板顶部的 236x59 页签条：背包高亮用 WeaponLeftTab.tga，
// 角色高亮用 CharLeftTab.tga。点左半区回武器，点右半区进角色。
class CLeftTab : public CMenuBitmap
{
public:
	typedef CMenuBitmap BaseClass;

	CLeftTab() : m_pPage( NULL ), m_bCharTab( false ) { }

	void Draw() override;
	const char *Key( int key, int down ) override;

	CMenuArmory *m_pPage;
	bool m_bCharTab;	// true=角色页签图，false=背包页签图
};

// ------------------------------------------------------------ 3-state picture button
class CPicState : public CMenuBitmap
{
public:
	typedef CMenuBitmap BaseClass;

	CPicState() : m_bActive( false ), m_bNoDraw( false ), m_bNoHoverSound( false )
	{
		m_szUp[0] = m_szFocus[0] = m_szPress[0] = 0;
		iFlags |= QMF_ACT_ONRELEASE;
		// 三种状态都必须透明绘制：默认 QM_DRAWNORMAL 走 PIC_Draw 不吃 alpha，
		// 按钮 TGA 的透明区会被画成黑底（按钮里一块黑）
		SetRenderMode( QM_DRAWTRANS, QM_DRAWTRANS, QM_DRAWTRANS );
	}

	void Draw() override
	{
		if( m_bNoDraw ) return;	// 只是不画 TGA，按钮仍然可见可点
		BaseClass::Draw();
	}

	void Setup( const char *prefix )
	{
		Q_strncpy( m_szPrefix, prefix, sizeof( m_szPrefix ) );
		snprintf( m_szUp, sizeof( m_szUp ), "gfx/shell/armory/%s_up.tga", prefix );
		snprintf( m_szFocus, sizeof( m_szFocus ), "gfx/shell/armory/%s_focus.tga", prefix );
		snprintf( m_szPress, sizeof( m_szPress ), "gfx/shell/armory/%s_down.tga", prefix );
		szPic = m_szUp;
		szFocusPic = m_szFocus;
		szPressPic = m_szPress;
	}

	void Setup3( const char *up, const char *focus, const char *press )
	{
		Q_strncpy( m_szUp, up, sizeof( m_szUp ) );
		Q_strncpy( m_szFocus, focus, sizeof( m_szFocus ) );
		Q_strncpy( m_szPress, press, sizeof( m_szPress ) );
		m_szPrefix[0] = 0;
		szPic = m_szUp;
		szFocusPic = m_szFocus;
		szPressPic = m_szPress;
	}

	void SetActive( bool active )
	{
		m_bActive = active;
		szPic = active ? m_szPress : m_szUp;
		szFocusPic = active ? m_szPress : m_szFocus;
		szPressPic = m_szPress;
	}

	// 当前页对应的按钮：仍可点（点了内部直接忽略），但不播悬停音
	bool m_bNoHoverSound;

	char m_szPrefix[24];
	char m_szUp[64];
	char m_szFocus[64];
	char m_szPress[64];
	bool m_bActive;
	bool m_bNoDraw;
};

// ------------------------------------------------------------ 解除 button (purple, like CF)
static void ArmoryUnequip( int slot );

class CTextButton : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CTextButton() : m_iSlot( 0 )
	{
		SetCharSize( QM_SMALLFONT );
		iFlags |= QMF_ACT_ONRELEASE;
	}

	void Draw() override;
	const char *Key( int key, int down ) override;

	int m_iSlot;
};

void CTextButton::Draw()
{
	// “解除”用素材原图 ExtractUp/Focus（紫色药丸），不再自绘紫块+文字
	static HIMAGE hUp = 0, hFocus = 0;

	if( !hUp )
	{
		hUp = EngFuncs::PIC_Load( ART_UNEQ_UP );
		hFocus = EngFuncs::PIC_Load( ART_UNEQ_FOCUS );
	}

	bool hot = ( iFlags & QMF_HASMOUSEFOCUS ) != 0;
	HIMAGE h = ( hot && hFocus ) ? hFocus : hUp;
	if( !h )
		return;

	EngFuncs::PIC_Set( h, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( m_scPos, m_scSize );
}

const char *CTextButton::Key( int key, int down )
{
	if( key != K_MOUSE1 )
		return 0;

	if( !down && ( iFlags & QMF_HASMOUSEFOCUS ) )
		ArmoryUnequip( m_iSlot );

	return uiSoundNull;
}

// ------------------------------------------------------------ weapon grid
// 卡片右下角的“维修”热区
static void CardRepairRect( Point pos, Size size, Point &p, Size &s )
{
	// 维修按钮与解除按钮同尺寸同比例：虚拟 46x30（35 偏高，同步回 30）；
	// 中心仍落在原维修按钮中心（0.60w+0.19w/2, 0.475h+0.31h/2），点击命中同矩形
	// 按 CF 参考图二：维修按钮中心在卡片 65% 宽处（解除在 86%），底贴卡片下缘
	float cx = pos.x + size.w * 0.65f;

	s.w = (int)( 46 * uiStatic.scaleX );
	s.h = (int)( 30 * uiStatic.scaleY );
	p.x = (int)( cx - s.w / 2 );
	// 下移对齐卡片下边缘：按钮底距卡片底 6 虚拟像素
	p.y = pos.y + size.h - s.h - (int)( 6 * uiStatic.scaleY );
}

// ------------------------------------------------------------ characters (角色仓库)
#define CHAR_MAX	2

// 一个角色只占一张卡：卡上自带「保卫者/潜伏者」小牌，点它就切阵营
struct CharDef
{
	const char *id;			// 存档 key 前缀（实际 key = sas_gr / sas_bl）
	const char *name;		// 卡面名字
	const char *art;		// 保卫者立绘（大图，左侧预览用）
	const char *artBL;		// 潜伏者立绘
	const char *card;		// 角色卡图标（item 文件夹里的那张小卡图）
};

// 角色卡图现在放在 armory/item/ 下；设备上资源包若还是老的 Character/ 路径，自动回退
// 女角色 ULP 立绘/卡图还没进资源包时，先拿 SAS 同一张顶着，避免空卡
static void ArmoryCharArtFallback( const char *art, char *out, int sz )
{
	if( !art ) { Q_strncpy( out, "", sz ); return; }

	const char *rep = NULL;

	if( strstr( art, "ULP_X_GR" ) ) rep = "SAS_GR";
	else if( strstr( art, "ULP_X_BL" ) ) rep = "SAS_BL";
	else if( strstr( art, "/ULP." ) ) rep = "/sas.";

	if( !rep ) { Q_strncpy( out, "", sz ); return; }

	const char *p = strstr( art, "ULP_X_GR" );
	const char *len = "ULP_X_GR";

	if( !p ) { p = strstr( art, "ULP_X_BL" ); len = "ULP_X_BL"; }
	if( !p ) { p = strstr( art, "/ULP." ); len = "/ULP."; }

	snprintf( out, sz, "%.*s%s%s", (int)( p - art ), art, rep, p + strlen( len ) );
}

static void ArmoryCharArtAlt( const char *art, char *out, int sz )
{
	const char *p = art ? strstr( art, "/item/" ) : NULL;

	if( p )
		snprintf( out, sz, "%.*s/Character/%s", (int)( p - art ), art, p + 6 );
	else
		Q_strncpy( out, art ? art : "", sz );
}

static CharDef g_Chars[CHAR_MAX] =
{
	{ "sas", "SAS", "gfx/shell/armory/Character/SAS_GR.tga", "gfx/shell/armory/Character/SAS_BL.tga", "gfx/shell/armory/item/sas.tga" },
	{ "ulp", "ULP", "gfx/shell/armory/Character/ULP_X_GR.tga", "gfx/shell/armory/Character/ULP_X_BL.tga", "gfx/shell/armory/item/ULP.tga" },
};

static void CharMakeKey( char *buf, int sz, int i, int side )
{
	snprintf( buf, sz, "%s_%s", g_Chars[i].id, side ? "bl" : "gr" );
}

// 已拥有集合：cl_char_owned 为空 = 全部拥有，否则是 "id;id;" 这样的列表
static bool CharOwned( int i )
{
	if( i < 0 || i >= CHAR_MAX ) return false;

	const char *s = EngFuncs::GetCvarString( "cl_char_owned" );

	if( !s || !s[0] ) return true;

	char list[256];
	snprintf( list, sizeof( list ), ";%s;", s );

	for( int side = 0; side < 2; side++ )
	{
		char key[64];
		CharMakeKey( key, sizeof( key ), i, side );

		char probe[80];
		snprintf( probe, sizeof( probe ), ";%s;", key );

		if( strstr( list, probe ) )
			return true;
	}

	char probe[80];
	snprintf( probe, sizeof( probe ), ";%s;", g_Chars[i].id );

	return strstr( list, probe ) != NULL;
}

static int g_iCharSelSide = 0;	// CharSelected 顺手把选中角色当前阵营带出来

// 房间页选的阵营，开局时写进 cf_join_team：1 = 潜伏者(T)，2 = 保卫者(CT)
static int g_iRoomJoinTeam = 1;

static int CharSelected( void )
{
	const char *v = EngFuncs::GetCvarString( "cl_character" );

	g_iCharSelSide = 0;

	if( !v || !v[0] )
		return 0;

	for( int i = 0; i < CHAR_MAX; i++ )
	{
		for( int side = 0; side < 2; side++ )
		{
			char key[64];
			CharMakeKey( key, sizeof( key ), i, side );

			if( !stricmp( v, key ) )
			{
				g_iCharSelSide = side;
				return i;
			}
		}
	}

	// 兼容老存档：只存了 "sas" 这种短 id
	for( int i = 0; i < CHAR_MAX; i++ )
	{
		if( !stricmp( v, g_Chars[i].id ) )
			return i;
	}

	return 0;
}

static void CharDestroyOne( int i )
{
	if( i < 0 || i >= CHAR_MAX ) return;

	if( CharSelected() == i )
	{
		Con_Printf( "The character in use cannot be destroyed.\n" );
		return;
	}

	char list[192];
	list[0] = 0;

	for( int k = 0; k < CHAR_MAX; k++ )
	{
		if( k == i || !CharOwned( k ) )
			continue;

		for( int side = 0; side < 2; side++ )
		{
			char key[64];
			CharMakeKey( key, sizeof( key ), k, side );

			strncat( list, key, sizeof( list ) - strlen( list ) - 1 );
			strncat( list, ";", sizeof( list ) - strlen( list ) - 1 );
		}
	}

	EngFuncs::CvarSetString( "cl_char_owned", list );
	Con_Printf( "Destroyed character %s (console: cl_char_owned \"\" restores all)\n", g_Chars[i].name );
}

class CWeaponGrid : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CWeaponGrid() : m_iCount( 0 ), m_iOffset( 0 ), m_bHold( false ), m_bSliding( false ),
		m_iPressCell( -1 ), m_iPressY( 0 ), m_flDrag( 0 ), m_hBox( 0 ), m_hSel( 0 ),
		m_hBarBg( 0 ), m_hFill( 0 ), m_hRepair( 0 ), m_hFocus( 0 ), m_bShowRepair( true ),
		m_bCharMode( false ), m_bItemMode( false ), m_bCardMode( false ), m_hBoxItem( 0 )
	{
		SetCharSize( QM_SMALLFONT );
		eFocusAnimation = QM_HIGHLIGHTIFFOCUS;

		for( int i = 0; i < MAX_CELLS; i++ )
		{
			m_iDura[i] = 100;
			m_szNames[i][0] = 0;
			m_szIcons[i][0] = 0;
			m_hIcon[i] = 0;
			m_hIconBL[i] = 0;
			m_iCharSide[i] = 0;
			m_bEquipped[i] = false;
			m_iSlot[i] = m_iVal[i] = -1;
		}
	}

	void SetEntry( int i, const char *name, const char *icon, bool equipped, int slot, int val );
	void SetCount( int count );
	void ResetScroll() { m_iOffset = 0; }
	void ScrollRows( int steps );

	void Draw() override;
	const char *Key( int key, int down ) override;

	int Rows() const { return ( m_iCount + GRID_COLS - 1 ) / GRID_COLS; }
	int MaxOffset() const;
	void CellMetrics( int &cellW, int &cellH, int &gx, int &gy, int &sbW ) const;
	Point CellOrigin( int row, int col, int cellW, int cellH, int gx, int gy ) const;
	int HitCell( int cx, int cy ) const;
	bool InUpArrow( int cx, int cy ) const;
	bool InDownArrow( int cx, int cy ) const;
	bool InTrack( int cx, int cy ) const;
	void ApplyThumb( int cy );

	int m_iCount;
	int m_iOffset;
	bool m_bHold, m_bSliding;
	int m_iPressCell, m_iPressY;
	float m_flDrag;
	HIMAGE m_hBox, m_hSel;
	HIMAGE m_hBarBg, m_hFill, m_hRepair, m_hFocus;
	bool m_bShowRepair;	// 道具/投掷物页不显示维修与耐久条
	bool m_bCharMode;
	bool m_bItemMode;		// 道具页护甲：框用 UniBox1.tga
	bool m_bCardMode;		// 名片页：格子里画整张 256x29 名片条，不画武器图标框
	HIMAGE m_hBoxItem;	// true=角色页：格子画角色立绘 + 阵营，右下角画摧毁
	int m_iDura[MAX_CELLS];

	int CharSide( int cell ) const { return ( cell >= 0 && cell < MAX_CELLS ) ? m_iCharSide[cell] : 0; }

	int Durability( int i ) const { return ( i >= 0 && i < MAX_CELLS ) ? m_iDura[i] : 100; }
	void SetDurability( int i, int d ) { if( i >= 0 && i < MAX_CELLS ) m_iDura[i] = d; }

	char m_szNames[MAX_CELLS][48];
	char m_szIcons[MAX_CELLS][64];
	HIMAGE m_hIcon[MAX_CELLS];
	HIMAGE m_hIconBL[MAX_CELLS];	// 角色页：潜伏者立绘缓存
	int m_iCharSide[MAX_CELLS];	// 角色页：0=保卫者 1=潜伏者
	bool m_bEquipped[MAX_CELLS];
	int m_iSlot[MAX_CELLS];
	int m_iVal[MAX_CELLS];
};

void CWeaponGrid::SetEntry( int i, const char *name, const char *icon, bool equipped, int slot, int val )
{
	if( i < 0 || i >= MAX_CELLS ) return;

	Q_strncpy( m_szNames[i], name ? name : "", sizeof( m_szNames[i] ) );

	const char *ic = icon ? icon : "";

	if( stricmp( m_szIcons[i], ic ) )
	{
		m_hIcon[i] = 0;	// reload if the icon changed
		Q_strncpy( m_szIcons[i], ic, sizeof( m_szIcons[i] ) );
	}

	m_bEquipped[i] = equipped;
	m_iSlot[i] = slot;
	m_iVal[i] = val;
}

void CWeaponGrid::SetCount( int count )
{
	m_iCount = ( count > MAX_CELLS ) ? MAX_CELLS : count;

	int maxOffset = MaxOffset();

	if( m_iOffset > maxOffset ) m_iOffset = maxOffset;
	if( m_iOffset < 0 ) m_iOffset = 0;
}

int CWeaponGrid::MaxOffset() const
{
	int rows = Rows();

	if( rows <= GRID_VIS_ROWS ) return 0;

	return rows - GRID_VIS_ROWS;
}

void CWeaponGrid::CellMetrics( int &cellW, int &cellH, int &gx, int &gy, int &sbW ) const
{
	gx = (int)( CELL_GX * uiStatic.scaleX );
	gy = (int)( CELL_GY * uiStatic.scaleY );
	sbW = (int)( SB_W * uiStatic.scaleX );

	cellW = ( m_scSize.w - sbW - GRID_COLS * gx ) / GRID_COLS;
	cellH = ( m_scSize.h - ( GRID_VIS_ROWS - 1 ) * gy ) / GRID_VIS_ROWS;
}

Point CWeaponGrid::CellOrigin( int row, int col, int cellW, int cellH, int gx, int gy ) const
{
	Point p;
	p.x = m_scPos.x + col * ( cellW + gx );
	p.y = m_scPos.y + row * ( cellH + gy );
	return p;
}

int CWeaponGrid::HitCell( int cx, int cy ) const
{
	int cellW, cellH, gx, gy, sbW;

	CellMetrics( cellW, cellH, gx, gy, sbW );

	if( InTrack( cx, cy ) || InUpArrow( cx, cy ) || InDownArrow( cx, cy ) )
		return -1;

	for( int vr = 0; vr < GRID_VIS_ROWS; vr++ )
	{
		for( int col = 0; col < GRID_COLS; col++ )
		{
			Point p = CellOrigin( vr, col, cellW, cellH, gx, gy );

			if( cx >= p.x && cx <= p.x + cellW && cy >= p.y && cy <= p.y + cellH )
			{
				int row = m_iOffset + vr;
				int idx = row * GRID_COLS + col;

				if( idx < m_iCount ) return idx;
			}
		}
	}

	return -1;
}

bool CWeaponGrid::InUpArrow( int cx, int cy ) const
{
	int aw = (int)( SB_ARROW * uiStatic.scaleX );
	int right = m_scPos.x + m_scSize.w + (int)( SB_DX * uiStatic.scaleX );

	return( cy >= m_scPos.y && cy <= m_scPos.y + aw &&
		cx >= right - aw && cx <= right );
}

bool CWeaponGrid::InDownArrow( int cx, int cy ) const
{
	int aw = (int)( SB_ARROW * uiStatic.scaleX );
	int right = m_scPos.x + m_scSize.w + (int)( SB_DX * uiStatic.scaleX );
	int dy = (int)( SB_DY * uiStatic.scaleY );

	return( cy >= m_scPos.y + m_scSize.h - aw + dy && cy <= m_scPos.y + m_scSize.h + dy &&
		cx >= right - aw && cx <= right );
}

bool CWeaponGrid::InTrack( int cx, int cy ) const
{
	int aw = (int)( SB_ARROW * uiStatic.scaleX );
	int sw = (int)( SB_W * uiStatic.scaleX );

	int right = m_scPos.x + m_scSize.w + (int)( SB_DX * uiStatic.scaleX );

	return( cx >= right - sw && cx <= right &&
		cy > m_scPos.y + aw && cy < m_scPos.y + m_scSize.h - aw + (int)( SB_DY * uiStatic.scaleY ) );
}

void CWeaponGrid::ApplyThumb( int cy )
{
	int awY = (int)( SB_ARROW * uiStatic.scaleY );
	int trackH = m_scSize.h - 2 * awY + (int)( SB_DY * uiStatic.scaleY );
	int rows = Rows();

	if( rows <= GRID_VIS_ROWS ) return;

	int thumbH = trackH * GRID_VIS_ROWS / rows;

	if( thumbH < 40 ) thumbH = 40;

	int travel = trackH - thumbH;
	int maxOffset = MaxOffset();

	if( travel <= 0 || maxOffset <= 0 ) return;

	int t = cy - ( m_scPos.y + awY ) - thumbH / 2;

	if( t < 0 ) t = 0;
	if( t > travel ) t = travel;

	m_iOffset = t * maxOffset / travel;
}

void CWeaponGrid::ScrollRows( int steps )
{
	int maxOffset = MaxOffset();

	m_iOffset += steps;

	if( m_iOffset < 0 ) m_iOffset = 0;
	if( m_iOffset > maxOffset ) m_iOffset = maxOffset;
}

const char *CWeaponGrid::Key( int key, int down )
{
	if( !m_iCount )
		return 0;

	switch( key )
	{
	case K_MOUSE1:
		if( down )
		{
			if( !( iFlags & QMF_HASMOUSEFOCUS ) )
				return uiSoundNull;

			if( InUpArrow( uiStatic.cursorX, uiStatic.cursorY ) )
			{
				ScrollRows( -1 );
				return uiSoundNull;
			}

			if( InDownArrow( uiStatic.cursorX, uiStatic.cursorY ) )
			{
				ScrollRows( 1 );
				return uiSoundNull;
			}

			if( InTrack( uiStatic.cursorX, uiStatic.cursorY ) )
			{
				m_bSliding = true;
				ApplyThumb( uiStatic.cursorY );
				return uiSoundNull;
			}

			int cell = HitCell( uiStatic.cursorX, uiStatic.cursorY );

			if( cell >= 0 )
			{
				int cellW, cellH, gx, gy, sbW;
				CellMetrics( cellW, cellH, gx, gy, sbW );

				int vr = cell / GRID_COLS - m_iOffset;
				int col = cell % GRID_COLS;
				Point pos( m_scPos.x + col * ( cellW + gx ), m_scPos.y + vr * ( cellH + gy ) );
				Point rp;
				Size rs;

				// 只有显示维修按钮的页面才检测维修点击；
				// 这里不能 break（会跳出 case，把下面的按下/装备逻辑一起跳过）
				if( m_bShowRepair )
				{
					CardRepairRect( pos, Size( cellW, cellH ), rp, rs );

					if( uiStatic.cursorX >= rp.x && uiStatic.cursorX <= rp.x + rs.w &&
						uiStatic.cursorY >= rp.y && uiStatic.cursorY <= rp.y + rs.h )
					{
						ArmoryRepair( cell );
						return uiSoundNull;
					}
				}
			}

			// 角色卡：右下角那块是「摧毁」，别当成装备/使用
			if( m_bCharMode && cell >= 0 )
			{
				int cw, chh, gx2, gy2, sb2;
				CellMetrics( cw, chh, gx2, gy2, sb2 );

				int vrow = cell / GRID_COLS - m_iOffset;
				int ccol = cell % GRID_COLS;
				Point cp( m_scPos.x + ccol * ( cw + gx2 ), m_scPos.y + vrow * ( chh + gy2 ) );

				// 摧毁按钮 46x30
				int bw = (int)( 46 * uiStatic.scaleX );
				int bh = (int)( 30 * uiStatic.scaleY );
				int bx = cp.x + cw - bw - (int)( 8 * uiStatic.scaleX );
				int by = cp.y + chh - bh - (int)( 6 * uiStatic.scaleY );

				if( uiStatic.cursorX >= bx && uiStatic.cursorX <= bx + bw &&
					uiStatic.cursorY >= by && uiStatic.cursorY <= by + bh )
				{
					ArmoryCharDestroy( m_iVal[cell] );
					return uiSoundNull;
				}
			}

			m_bHold = true;
			m_flDrag = 0;
			m_iPressY = uiStatic.cursorY;
			m_iPressCell = cell;

			return uiSoundNull;
		}

		m_bSliding = false;

		if( m_bHold )
		{
			m_bHold = false;

			int dy = uiStatic.cursorY - m_iPressY;

			if( dy > -14 && dy < 14 && m_iPressCell >= 0 )
				ArmoryEquip( m_iPressCell );

			m_iPressCell = -1;
		}

		return uiSoundNull;

	case K_MWHEELUP:
		if( down ) ScrollRows( -1 );
		return uiSoundNull;

	case K_MWHEELDOWN:
		if( down ) ScrollRows( 1 );
		return uiSoundNull;
	}

	return 0;
}

static void DrawStretched( HIMAGE hPic, Point pos, Size size, int r, int g, int b, int a )
{
	if( !hPic ) return;
	EngFuncs::PIC_Set( hPic, r, g, b, a );
	EngFuncs::PIC_DrawTrans( pos, size );
}

void CWeaponGrid::Draw()
{
	int cellW, cellH, gx, gy, sbW;

	CellMetrics( cellW, cellH, gx, gy, sbW );

	// 按住列表拖动：和原生地图列表一样按像素连续滚行
	if( g_bCursorDown && m_bHold && ( iFlags & QMF_HASMOUSEFOCUS ) )
	{
		m_flDrag += cursorDY;

		int step = cellH + gy;

		while( step > 0 && m_flDrag >= step )
		{
			m_flDrag -= step;
			ScrollRows( -1 );
		}

		while( step > 0 && m_flDrag <= -step )
		{
			m_flDrag += step;
			ScrollRows( 1 );
		}
	}

	if( m_bSliding )
		ApplyThumb( uiStatic.cursorY );

	// 道具页（护甲）三个格子用 UI_Shop2/UniBox1.tga 做框，其余页仍是 Box1
	if( m_bItemMode )
	{
		if( !m_hBoxItem ) m_hBoxItem = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Shop2/UniBox1.tga" );
		if( !m_hBoxItem ) m_hBoxItem = EngFuncs::PIC_Load( ART_BOX );
	}

	if( !m_hBox ) m_hBox = EngFuncs::PIC_Load( ART_BOX );
	if( !m_hSel ) m_hSel = EngFuncs::PIC_Load( ART_BOX_SEL );
	if( !m_hFocus ) m_hFocus = EngFuncs::PIC_Load( "gfx/shell/armory/BoxFocus.tga" );

	int focusedCell = HitCell( uiStatic.cursorX, uiStatic.cursorY );

	for( int vr = 0; vr < GRID_VIS_ROWS; vr++ )
	{
		for( int col = 0; col < GRID_COLS; col++ )
		{
			int idx = ( m_iOffset + vr ) * GRID_COLS + col;

			if( idx >= m_iCount )
				continue;

			Point pos = CellOrigin( vr, col, cellW, cellH, gx, gy );
			Size size( cellW, cellH );

			bool focused = ( idx == focusedCell );

			DrawStretched( m_bItemMode ? m_hBoxItem : m_hBox, pos, size, 255, 255, 255, 255 );

			if( m_bEquipped[idx] )
			{
				DrawStretched( m_hSel, pos, size, 255, 255, 255, 255 );
			}
			// 不再叠加悬停白色蒙层：Box1 是圆角透明四角，
			// 直角 FillRect 会在四个角露出白色直角块；悬停只保留名字变亮

			// 图标画在格子左侧相框里
			Point picArea( pos.x + (int)( size.w * 0.02f ), pos.y + (int)( size.h * 0.15f ) );
			Size picBox( (int)( size.w * 0.46f ), (int)( size.h * 0.68f ) );

			// 悬停高亮：BoxFocus.tga 精确对齐 Box1 左侧相框四角。
			// 按 241x80 原图量得相框矩形 x=8,y=8,w=118,h=63（内框外扩 2px），
			// 先画框再画武器图标；不再用 picArea/picBox（那组比例四角对不上）
			if( focused && !m_bEquipped[idx] )
			{
				Point fp( pos.x + (int)( size.w * ( 8.0f / 241.0f ) ),
					pos.y + (int)( size.h * ( 8.0f / 80.0f ) ) );
				Size fs( (int)( size.w * ( 118.0f / 241.0f ) ),
					(int)( size.h * ( 63.0f / 80.0f ) ) );
				DrawStretched( m_hFocus, fp, fs, 255, 255, 255, 255 );
			}

			if( m_szIcons[idx][0] )
			{
				if( !m_hIcon[idx] )
				{
					m_hIcon[idx] = EngFuncs::PIC_Load( m_szIcons[idx] );

					if( !m_hIcon[idx] )
					{
						char alt[96];
						ArmoryCharArtAlt( m_szIcons[idx], alt, sizeof( alt ) );
						m_hIcon[idx] = EngFuncs::PIC_Load( alt );

						if( !m_hIcon[idx] )
						{
							char fb[96];
							ArmoryCharArtFallback( m_szIcons[idx], fb, sizeof( fb ) );

							if( fb[0] )
								m_hIcon[idx] = EngFuncs::PIC_Load( fb );
						}

						if( !m_hIcon[idx] )
							Con_Printf( "char card art missing: %s (also %s)\n", m_szIcons[idx], alt );
					}
				}

				HIMAGE hPic = m_hIcon[idx];

				// 角色页：选了潜伏者就把立绘换成 _BL 那张（缓存单独存）
				if( m_bCharMode && m_iCharSide[idx] )
				{
					char alt[64];
					Q_strncpy( alt, m_szIcons[idx], sizeof( alt ) );

					char *pTag = strstr( alt, "_GR.tga" );

					if( pTag )
					{
						strcpy( pTag, "_BL.tga" );

						if( !m_hIconBL[idx] )
							m_hIconBL[idx] = EngFuncs::PIC_Load( alt );

						if( m_hIconBL[idx] )
							hPic = m_hIconBL[idx];
					}
				}

				if( m_bCardMode && hPic )
				{
					// 名片小卡图直接铺满 Box1 左侧那个内窗，四角严格贴框：
					// 内窗按 241x80 原图量得 x=8,y=8,w=118,h=63（和 BoxFocus 用同一组比例）
					Point fp( pos.x + (int)( size.w * ( 8.0f / 241.0f ) ),
						pos.y + (int)( size.h * ( 8.0f / 80.0f ) ) );
					Size fs( (int)( size.w * ( 118.0f / 241.0f ) ),
						(int)( size.h * ( 63.0f / 80.0f ) ) );

					EngFuncs::PIC_Set( hPic, 255, 255, 255 );
					EngFuncs::PIC_DrawTrans( fp, fs );
				}
				else if( hPic )
				{
					// 与左侧装备槽同一图标尺寸，不再按网格小相框单独缩小
					Size drawSize = ArmoryIconSize( hPic );
					Point picPos;

					if( m_bCharMode || m_bItemMode )
					{
						// 角色卡图 / 护甲图（item 里的 113x58 小图）等比塞进左侧相框，居中不溢出
						int dh = picBox.h;
						int dw = ( drawSize.h > 0 ) ? ( dh * drawSize.w / drawSize.h ) : ( dh / 2 );

						if( dw > picBox.w )
						{
							dw = picBox.w;
							dh = ( drawSize.w > 0 ) ? ( dw * drawSize.h / drawSize.w ) : dh;
						}

						drawSize.w = dw;
						drawSize.h = dh;
					}

					picPos.x = picArea.x + ( picBox.w - drawSize.w ) / 2;
					if( picPos.x < pos.x + 2 ) picPos.x = pos.x + 2;	// 不画出卡片左缘
					picPos.y = picArea.y + ( picBox.h - drawSize.h ) / 2;

					EngFuncs::PIC_Set( hPic, 255, 255, 255 );
					EngFuncs::PIC_DrawTrans( picPos, drawSize );
				}
			}
			else
			{
				// 装备槽空槽 / 加载失败：角色页打 MISS 方便一眼看出是不是图没加载
				UI_DrawString( font, picArea, picBox, m_bCharMode ? "MISS" : "NONE",
					m_bCharMode ? PackRGBA( 255, 60, 60, 255 ) : PackRGBA( 150, 150, 150, 255 ),
					m_scChSize, QM_CENTER, ETF_SHADOW );
			}

			if( m_bCardMode )
				continue;		// 名片条已经占满整格，不再写名字/角色标签/维修

			// 名字写在格子右侧铭牌上
			int textTop = pos.y + (int)( size.h * 0.07f );

			Point textPos( pos.x + (int)( size.w * 0.585f ), textTop );
			Size textSize( (int)( size.w * 0.38f ), m_scChSize );

			unsigned int textColor = m_bEquipped[idx] ? PackRGBA( 255, 214, 120, 255 )
				: ( focused ? PackRGBA( 255, 255, 255, 255 ) : PackRGBA( 232, 222, 198, 255 ) );

			UI_DrawString( font, textPos, textSize, m_szNames[idx], textColor,
				m_scChSize, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

			// 角色卡：名字下面一行阵营，右下角「使用中」/「摧毁」
			if( m_bCharMode )
			{
				int bandBottom = pos.y + size.h - (int)( 6 * uiStatic.scaleY );

				// 摧毁按钮：和维修按钮同尺寸 46x30，贴卡片右下角
				if( !m_bEquipped[idx] )
				{
					static HIMAGE hDel = 0;
					if( !hDel ) hDel = EngFuncs::PIC_Load( "gfx/shell/armory/DeleteUp.tga" );

					if( hDel )
					{
						int bw = (int)( 46 * uiStatic.scaleX );
						int bh = (int)( 30 * uiStatic.scaleY );

						EngFuncs::PIC_Set( hDel, 255, 255, 255 );
						EngFuncs::PIC_DrawTrans( Point( pos.x + size.w - bw - (int)( 8 * uiStatic.scaleX ),
							bandBottom - bh ), Size( bw, bh ) );
					}
				}

				// 装备中的角色：立绘框右下角贴「角色」黄牌（MainCharacter.tga）
				if( m_bEquipped[idx] )
				{
					static HIMAGE hBadge = 0;
					if( !hBadge ) hBadge = EngFuncs::PIC_Load( "gfx/shell/armory/MainCharacter.tga" );

					if( hBadge )
					{
						int bh2 = (int)( 23 * uiStatic.scaleY );
						int bw2 = (int)( 42 * uiStatic.scaleX );

						EngFuncs::PIC_Set( hBadge, 255, 255, 255 );
						EngFuncs::PIC_DrawTrans( Point( picArea.x + picBox.w - bw2,
							picArea.y + picBox.h - bh2 ), Size( bw2, bh2 ) );
					}

					int th2 = (int)( m_scChSize * 0.80f );

					UI_DrawString( font, Point( textPos.x, pos.y + (int)( size.h * 0.40f ) ),
						Size( textSize.w, th2 ), "In Use", PackRGBA( 255, 96, 78, 255 ),
						th2, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );
				}

				continue;	// 角色卡没有耐久条/维修按钮
			}

			if( !m_bShowRepair )
				continue;	// 道具/投掷物页不画耐久条和维修按钮 TGA

			// 耐久条（repair_bg + Guage 填充）
			if( !m_hBarBg ) m_hBarBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Character_Uniform/repair_bg.tga" );
			if( !m_hFill ) m_hFill = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/Guage_5.tga" );

			// 按 CF 参考图二：进度条左缘与维修按钮对齐，右缘到卡片 94% 宽；
			// 顶部 0.344h（原来 0.245h 偏上），高度 0.125h（原来 0.17h 偏厚）
			Point rpForBar;
			Size rsForBar;
			CardRepairRect( pos, size, rpForBar, rsForBar );

			Point barPos( rpForBar.x, pos.y + (int)( size.h * 0.344f ) );
			Size barSize( pos.x + (int)( size.w * 0.94f ) - rpForBar.x, (int)( size.h * 0.125f ) );

			DrawStretched( m_hBarBg, barPos, barSize, 255, 255, 255, 255 );

			int fillW = barSize.w * m_iDura[idx] / 100;

			if( fillW > 0 )
				DrawStretched( m_hFill, barPos, Size( fillW, barSize.h ), 255, 255, 255, 255 );

			// 维修按钮
			if( !m_hRepair ) m_hRepair = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Character_Uniform/RepairUp.tga" );

			Point rp;
			Size rs;
			CardRepairRect( pos, size, rp, rs );

			DrawStretched( m_hRepair, rp, rs, 255, 255, 255, 255 );
		}
	}

	// 滚动条：轨道 + 滑块 + 上下箭头（地图列表面板同款行为，换成本素材）
	int aw = (int)( SB_ARROW * uiStatic.scaleX );
	int awY = (int)( SB_ARROW * uiStatic.scaleY );
	int sw = (int)( SB_W * uiStatic.scaleX );
	int trackH = m_scSize.h - 2 * awY + (int)( SB_DY * uiStatic.scaleY );
	int rows = Rows();

	int sbRight = m_scPos.x + m_scSize.w + (int)( SB_DX * uiStatic.scaleX );

	// 不画轨道底色：凹槽直接透出 InvenBG 底图，只画滑块和上下箭头

	if( rows > GRID_VIS_ROWS && trackH > 0 )
	{
		int thumbH = trackH * GRID_VIS_ROWS / rows;

		if( thumbH < 40 ) thumbH = 40;
		if( thumbH > trackH ) thumbH = trackH;

		int travel = trackH - thumbH;
		int maxOffset = MaxOffset();

		int thumbY = m_scPos.y + awY;

		if( travel > 0 && maxOffset > 0 )
			thumbY += m_iOffset * travel / maxOffset;

		HIMAGE hThumb = EngFuncs::PIC_Load( ART_THUMB );

		DrawStretched( hThumb, Point( sbRight - sw, thumbY ), Size( sw, thumbH ), 255, 255, 255, 255 );
	}

	bool upHot = InUpArrow( uiStatic.cursorX, uiStatic.cursorY );
	bool dnHot = InDownArrow( uiStatic.cursorX, uiStatic.cursorY );

	UI_DrawPic( Point( sbRight - aw, m_scPos.y ), Size( aw, awY ), uiColorWhite,
		upHot ? "gfx/shell/armory/ScrollUpFocus.tga" : "gfx/shell/armory/ScrollUpUp.tga", QM_DRAWNORMAL );

	UI_DrawPic( Point( sbRight - aw, m_scPos.y + m_scSize.h - awY + (int)( SB_DY * uiStatic.scaleY ) ), Size( aw, awY ), uiColorWhite,
		dnHot ? "gfx/shell/armory/ScrollDownFocus.tga" : "gfx/shell/armory/ScrollDownUp.tga", QM_DRAWNORMAL );
}

// ------------------------------------------------------------ character preview (left panel)
class CCharPreview : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CCharPreview() : m_hArt( 0 ), m_iPadX( 0 ), m_iPadB( 0 ), m_iPadT( 0 ), m_iZoom( 100 ), m_iZoomW( 112 ) { m_szArt[0] = 0; }

	void SetArt( const char *art )
	{
		const char *a = art ? art : "";

		if( strcmp( m_szArt, a ) )
		{
			m_hArt = 0;
			Q_strncpy( m_szArt, a, sizeof( m_szArt ) );
		}
	}

	void Draw() override
	{
		if( !m_szArt[0] ) return;

		if( !m_hArt )
		{
			m_hArt = EngFuncs::PIC_Load( m_szArt );

			if( !m_hArt )
			{
				char alt[96];
				ArmoryCharArtAlt( m_szArt, alt, sizeof( alt ) );
				m_hArt = EngFuncs::PIC_Load( alt );

				if( !m_hArt )
				{
					char fb[96];
					ArmoryCharArtFallback( m_szArt, fb, sizeof( fb ) );

					if( fb[0] )
						m_hArt = EngFuncs::PIC_Load( fb );
				}
			}
		}
		if( !m_hArt ) return;

		Size isz = ArmoryIconSize( m_hArt );
		if( isz.w <= 0 || isz.h <= 0 ) return;

		// 人整个装进框里（CF 也是完整站姿、四周留边），底边留一点空，水平居中
		int padX = m_scSize.w * m_iPadX / 100;
		int padB = m_scSize.h * m_iPadB / 100;
		int availW = m_scSize.w - padX * 2;
		int availH = m_scSize.h - padB - m_scSize.h * m_iPadT / 100;

		int ih = availH * m_iZoom / 100;
		int iw = ih * isz.w / isz.h;

		int maxW = availW * m_iZoomW / 100;
		if( iw > maxW )
		{
			iw = maxW;
			ih = iw * isz.h / isz.w;
		}

		int ix = m_scPos.x + ( m_scSize.w - iw ) / 2;
		int iy = m_scPos.y + m_scSize.h - padB - ih;

		EngFuncs::PIC_Set( m_hArt, 255, 255, 255 );
		EngFuncs::PIC_EnableScissor( m_scPos.x, m_scPos.y, m_scSize.w, m_scSize.h );
		EngFuncs::PIC_DrawTrans( Point( ix, iy ), Size( iw, ih ) );
		EngFuncs::PIC_DisableScissor();
	}

	HIMAGE m_hArt;
	int m_iPadX;		// 左右留边（相对框宽百分比）
	int m_iPadB;		// 底部留边（相对框高百分比）
	int m_iPadT;		// 顶部留边（相对框高百分比）
	int m_iZoom;		// 立绘缩放（相对可用框高百分比）
	int m_iZoomW;		// 允许超出框宽的上限（相对可用框宽百分比）
	char m_szArt[80];
};

// ------------------------------------------------------------ loadout cards (home page)
static const int g_iCardSlots[7] = { 0, 1, 2, 6, 3, 4, 5 };
static const int g_iCardCats[7]  = { 0, 1, 2, 4, 3, 3, 3 };
static const char *g_szCardLabels[7] =
{
	"PRIMARY", "SECONDARY", "KNIFE", "ARMOR", "GRENADE 1", "GRENADE 2", "GRENADE 3"
};

class CLoadoutCards : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CLoadoutCards() : m_hBox( 0 )
	{
		SetCharSize( QM_SMALLFONT );
		eFocusAnimation = QM_HIGHLIGHTIFFOCUS;

		for( int i = 0; i < 4; i++ )
		{
			m_szIcon[i][0] = 0;
			m_hIcon[i] = 0;
		}
	}

	void Draw() override;
	const char *Key( int key, int down ) override;
	int HitCard( int cx, int cy ) const;

	HIMAGE m_hBox;
	HIMAGE m_hIcon[7];
	char m_szIcon[7][64];
};

int CLoadoutCards::HitCard( int cx, int cy ) const
{
	int gx = (int)( CELL_GX * uiStatic.scaleX );
	int gy = (int)( CELL_GY * uiStatic.scaleY );
	int cellW = ( m_scSize.w - gx ) / GRID_COLS;
	int cellH = ( m_scSize.h - ( GRID_VIS_ROWS - 1 ) * gy ) / GRID_VIS_ROWS;

	for( int i = 0; i < 4; i++ )
	{
		int col = i % GRID_COLS;
		int row = i / GRID_COLS;

		Point p( m_scPos.x + col * ( cellW + gx ), m_scPos.y + row * ( cellH + gy ) );

		if( cx >= p.x && cx <= p.x + cellW && cy >= p.y && cy <= p.y + cellH )
			return i;
	}

	return -1;
}

const char *CLoadoutCards::Key( int key, int down )
{
	if( key != K_MOUSE1 )
		return 0;

	if( down )
	{
		return uiSoundNull;
	}

	if( iFlags & QMF_HASMOUSEFOCUS )
	{
		int card = HitCard( uiStatic.cursorX, uiStatic.cursorY );

		if( card >= 0 )
		{
			ArmoryCard( card );
			return uiSoundNull;
		}
	}

	return uiSoundNull;
}

void CLoadoutCards::Draw()
{
	int gx = (int)( CELL_GX * uiStatic.scaleX );
	int gy = (int)( CELL_GY * uiStatic.scaleY );
	int cellW = ( m_scSize.w - gx ) / GRID_COLS;
	int cellH = ( m_scSize.h - ( GRID_VIS_ROWS - 1 ) * gy ) / GRID_VIS_ROWS;

	if( !m_hBox ) m_hBox = EngFuncs::PIC_Load( ART_BOX );

	int focusedCard = HitCard( uiStatic.cursorX, uiStatic.cursorY );

	for( int i = 0; i < 4; i++ )
	{
		int slot = g_iCardSlots[i];
		int val = SlotValue( slot );

		char icon[64];
		BuildIcon( icon, sizeof( icon ), slot, val );

		if( stricmp( m_szIcon[i], icon ) )
		{
			Q_strncpy( m_szIcon[i], icon, sizeof( m_szIcon[i] ) );
			m_hIcon[i] = icon[0] ? EngFuncs::PIC_Load( icon ) : 0;
		}

		int col = i % GRID_COLS;
		int row = i / GRID_COLS;

		Point pos( m_scPos.x + col * ( cellW + gx ), m_scPos.y + row * ( cellH + gy ) );
		Size size( cellW, cellH );

		DrawStretched( m_hBox, pos, size, 255, 255, 255, 255 );

		// 与武器网格一致：不画悬停白蒙层，避免圆角卡片四角露白

		Point picArea( pos.x + (int)( size.w * 0.02f ), pos.y + (int)( size.h * 0.12f ) );
		Size picBox( (int)( size.w * 0.54f ), (int)( size.h * 0.80f ) );

		if( m_hIcon[i] )
		{
			Size picSize = EngFuncs::PIC_Size( m_hIcon[i] );
			float scale = (float)picBox.w / (float)picSize.w;

			if( picSize.h * scale > picBox.h )
				scale = (float)picBox.h / (float)picSize.h;

			Size drawSize = picSize * scale;

			EngFuncs::PIC_Set( m_hIcon[i], 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( picArea.x + ( picBox.w - drawSize.w ) / 2,
				picArea.y + ( picBox.h - drawSize.h ) / 2 ), drawSize );
		}
		else
		{
			UI_DrawString( font, picArea, picBox, "NONE", PackRGBA( 150, 150, 150, 255 ),
				m_scChSize, QM_CENTER, ETF_SHADOW );
		}

		Point labelPos( pos.x + (int)( size.w * 0.585f ), pos.y + (int)( size.h * 0.16f ) );
		Size labelSize( (int)( size.w * 0.40f ), m_scChSize );

		UI_DrawString( font, labelPos, labelSize, g_szCardLabels[i], PackRGBA( 168, 148, 96, 255 ),
			m_scChSize, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

		Point valuePos( pos.x + (int)( size.w * 0.585f ), pos.y + (int)( size.h * 0.50f ) );
		Size valueSize( (int)( size.w * 0.40f ), m_scChSize );

		UI_DrawString( font, valuePos, valueSize, g_Slots[slot].names[val], PackRGBA( 255, 226, 150, 255 ),
			m_scChSize, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );
	}
}

// ------------------------------------------------------------ stub page (shop / point mall)
class CStubPage : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CStubPage() : m_pPage( NULL )
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
		SetCharSize( QM_BIGFONT );
	}

	void Draw() override;

	CMenuArmory *m_pPage;
};

// ------------------------------------------------------------ equipped showcase
class CArmoryEquipped : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CArmoryEquipped()
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;

		memset( m_hPic, 0, sizeof( m_hPic ) );
		memset( m_szIcon, 0, sizeof( m_szIcon ) );
	}

	void DrawSlot( int index, Point pos, Size size, const char *icon, bool fullWidth = false );
	void Draw() override;

	HIMAGE m_hPic[6];
	char m_szIcon[6][64];
};

void CArmoryEquipped::DrawSlot( int index, Point pos, Size size, const char *icon, bool fullWidth )
{
	if( index < 0 || index > 5 ) return;

	if( !icon || !icon[0] )
	{
		m_szIcon[index][0] = 0;
		m_hPic[index] = 0;
		return;
	}

	if( stricmp( m_szIcon[index], icon ) )
	{
		Q_strncpy( m_szIcon[index], icon, sizeof( m_szIcon[index] ) );
		m_hPic[index] = EngFuncs::PIC_Load( icon );
	}

	HIMAGE hPic = m_hPic[index];

	if( !hPic ) return;

	// 图标只画在槽位左侧的照片窗里，右边留给武器名和“解除”；
	// 雷位没有名牌，整格都是照片窗，所以按全宽铺
	Size inner( fullWidth ? size.w : (int)( size.w * 0.55f ), size.h );

	// 雷位小槽(60x31)图标：按用户要求放大 2.5 倍，图标明显出槽，以槽中心居中
	if( fullWidth )
	{
		inner.w = (int)( inner.w * 2.5f );
		inner.h = (int)( inner.h * 2.5f );
	}

	Size picSize = EngFuncs::PIC_Size( hPic );
	float scale = (float)inner.w / (float)picSize.w;

	if( picSize.h * scale > inner.h )
		scale = (float)inner.h / (float)picSize.h;

	Size drawSize = picSize * scale;

	EngFuncs::PIC_Set( hPic, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( Point( fullWidth ? pos.x + ( size.w - drawSize.w ) / 2 : pos.x + ( inner.w - drawSize.w ) / 2,
		pos.y + ( size.h - drawSize.h ) / 2 ), drawSize );
}

void CArmoryEquipped::Draw()
{
	char icon[64];

	ArmorySlotIcon( 0, icon, sizeof( icon ) );
	DrawSlot( 0, Point( (int)( EQ_X * uiStatic.scaleX ), (int)( EQ_Y * uiStatic.scaleY ) ),
		Size( (int)( EQ_W * uiStatic.scaleX ), (int)( EQ_H * uiStatic.scaleY ) ), icon, false );

	ArmorySlotIcon( 1, icon, sizeof( icon ) );
	DrawSlot( 1, Point( (int)( EQ_X * uiStatic.scaleX ), (int)( ( EQ_Y + EQ_DY ) * uiStatic.scaleY ) ),
		Size( (int)( EQ_W * uiStatic.scaleX ), (int)( EQ_H * uiStatic.scaleY ) ), icon, false );

	ArmorySlotIcon( 2, icon, sizeof( icon ) );
	DrawSlot( 2, Point( (int)( EQ_X * uiStatic.scaleX ), (int)( ( EQ_Y + 2 * EQ_DY ) * uiStatic.scaleY ) ),
		Size( (int)( EQ_W * uiStatic.scaleX ), (int)( EQ_H * uiStatic.scaleY ) ), icon, false );

	int gx[3] = { GS_X0, GS_X1, GS_X2 };

	for( int i = 0; i < 3; i++ )
	{
		ArmorySlotIcon( 3 + i, icon, sizeof( icon ) );
		DrawSlot( 3 + i, Point( (int)( gx[i] * uiStatic.scaleX ), (int)( GS_Y * uiStatic.scaleY ) ),
			Size( (int)( GS_W * uiStatic.scaleX ), (int)( GS_H * uiStatic.scaleY ) ), icon, true );
	}
}

// ------------------------------------------------------------ intro splash (LobbyHome 过场图)
// 打开仓库时先随机铺一张 LobbyHome 的 CF 过场图，点一下再进仓库界面
#define LOBBY_ART_DIR	"gfx/shell/armory/LobbyHome/"

static const char *g_szLobbyArt[] =
{
	LOBBY_ART_DIR "TITLE.tga",
	LOBBY_ART_DIR "TITLE1.tga",
	LOBBY_ART_DIR "TITLE2.tga",
	LOBBY_ART_DIR "TITLE3.tga",
	LOBBY_ART_DIR "TITLE4.tga",
	LOBBY_ART_DIR "TITLE5.tga",
	LOBBY_ART_DIR "TITLE (2).tga",
	LOBBY_ART_DIR "TITLE (3).tga",
	LOBBY_ART_DIR "TITLE (4).tga",
	LOBBY_ART_DIR "TITLE1 (2).tga"
};
#define LOBBY_ART_COUNT	( (int)( sizeof( g_szLobbyArt ) / sizeof( g_szLobbyArt[0] ) ) )

// 默认过场界面：CF ui_Server（服务器列表页底图），比 LobbyHome 随机图更贴近 1.0 流程
#define ART_SERVER_BG	"gfx/shell/armory/ui_Server/serverbg.tga"

// 全屏过场图（自绘）。不能用 CMenuPicButton 铺图：它的 DrawButton 固定用
// uiStatic.buttons_draw_width/height，全屏按钮也只画成一颗小按钮
class CIntroSplash : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CIntroSplash() : m_hPic( 0 )
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	}

	void SetArt( const char *path )
	{
		m_hPic = path ? EngFuncs::PIC_Load( path ) : 0;
	}

	void Draw() override
	{
		if( !m_hPic )
		{
			// 图缺失时用纯黑挡住下面的仓库界面，别露底
			UI_FillRect( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ), PackRGBA( 0, 0, 0, 255 ) );
			return;
		}

		EngFuncs::PIC_Set( m_hPic, 255, 255, 255, 255 );
		EngFuncs::PIC_Draw( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
	}

	HIMAGE m_hPic;
};

// 底部加载进度：Checking resource files (NN%) + 进度条，到 100% 自动进仓库
#define INTRO_DURATION_MS	2000	// 过场总时长（0% -> 100%）

static int	g_iIntroStart = 0;		// 过场开始的 uiStatic.realTime
static bool	g_bIntroTimeUp = false;	// 进度已满，等本帧画完后切换

class CIntroHint : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CIntroHint()
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	}

	void Draw() override
	{
		int elapsed = uiStatic.realTime - g_iIntroStart;
		int pct = (int)( (long long)elapsed * 100 / INTRO_DURATION_MS );

		if( pct < 0 ) pct = 0;
		if( pct > 100 ) pct = 100;
		if( pct >= 100 ) g_bIntroTimeUp = true;

		int w = (int)( 1024 * uiStatic.scaleX );
		int barTop = (int)( 706 * uiStatic.scaleY );
		int barH = (int)( 32 * uiStatic.scaleY );

		// 只画文字，不要黑色底条
		char text[64];
		snprintf( text, sizeof( text ), "Checking resource files (%d%%)", pct );

		// 只保留百分比文字，不画进度条；右对齐，留 40 右边距
		UI_DrawString( font, Point( 0, barTop ),
			Size( w - (int)( 40 * uiStatic.scaleX ), barH ), text,
			PackRGBA( 235, 235, 235, 255 ), (int)( 22 * uiStatic.scaleY ), QM_RIGHT, ETF_SHADOW );
	}
};

// ------------------------------------------------------------ ui_Server 服务器列表界面
// 加载进度走满后进入这一页：CF 服务器列表底图 + 进入/刷新/关闭 三个按钮
class CServerPanel : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CServerPanel() : m_hBg( 0 )
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	}

	void Draw() override
	{
		if( !m_hBg )
			m_hBg = EngFuncs::PIC_Load( "gfx/shell/armory/ui_Server/serverbg.tga" );

		if( !m_hBg )
		{
			UI_FillRect( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ), PackRGBA( 0, 0, 0, 255 ) );
			return;
		}

		EngFuncs::PIC_Set( m_hBg, 255, 255, 255, 255 );
		EngFuncs::PIC_Draw( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
	}

	HIMAGE m_hBg;
	char m_szMode[32], m_szMap[32];
};

// ------------------------------------------------------------ ui_Server 页的服务器列表
// 英文条目（菜单位图字体不支持中文），双网格：两列服务器 + 各自连接人数，共 4 栏
// CF/MoE 真实游戏模式（CreateGame.cpp 同一套）：名字 + 代码
static const char *g_szArmoryModeNames[8] =
{
	"Classic", "Deathmatch", "Team Deathmatch", "Biohazard 1",
	"Biohazard 3", "Biohazard Story", "Gun Game", "Zombie Base Builder"
};
static const char *g_szArmoryModeCodes[8] =
{
	"none", "dm", "tdm", "zb1", "zb3", "zbs", "gd", "zbb"
};

static const char *ModeCodeOf( const char *name )
{
	if( !name ) return "none";

	for( int i = 0; i < 8; i++ )
	{
		if( !strcmp( name, g_szArmoryModeNames[i] ) )
			return g_szArmoryModeCodes[i];
	}

	// 带编号的条目（"TeamDeathMatch 3"）按前缀匹配
	for( int i = 0; i < 8; i++ )
	{
		if( !strncmp( name, g_szArmoryModeNames[i], strlen( g_szArmoryModeNames[i] ) ) )
			return g_szArmoryModeCodes[i];
	}

	return "none";
}

class CServerMode : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CServerMode() : m_pPage( NULL ), m_iSelRow( 0 ), m_iSelCol( 0 )
	{
		m_iOffset = 0;
		m_bHold = false;
		m_bSliding = false;
		m_flDrag = 0;
		m_iPressY = 0;
		m_iPressRow = -1;
		m_iPressCol = -1;
		m_hThumb = 0;
		m_flLastTap = 0;

		SetCharSize( QM_SMALLFONT );
		iFlags = QMF_MOUSEONLY | QMF_SILENT;
	}

	static int Count() { return 24; }

	struct Entry { const char *name; int status; };	// 0 NORMAL 1 CROWDED 2 FULL

	static Entry At( int row, int col )
	{
		// 48 条 = 8 个真实模式 × 6 个编号；名字用 CreateGame.cpp 里的模式名
		static Entry tbl[24][2];
		static bool built = false;

		if( !built )
		{
			static char names[48][32];

			for( int i = 0; i < 48; i++ )
			{
				snprintf( names[i], sizeof( names[i] ), "%s %d",
					g_szArmoryModeNames[i / 6], i % 6 + 1 );

				Entry &e = tbl[i / 2][i % 2];
				e.name = names[i];

				// 状态：满 / 拥挤 / 正常都有，保证三种颜色都能看到
				e.status = ( i % 7 == 0 ) ? 2 : ( ( i % 3 == 0 ) ? 1 : 0 );
			}

			built = true;
		}

		if( row < 0 || row >= Count() || col < 0 || col > 1 )
			return tbl[0][0];

		return tbl[row][col];
	}

	// 条目 -> 游戏模式代码（进游戏实际用的 mp_gamemode）
	static const char *CodeOf( const char *name )
	{
		return ModeCodeOf( name );
	}

	int RowHeight() const { return (int)( 28 * uiStatic.scaleY ); }
	int SbWidth() const { return (int)( SB_W * uiStatic.scaleX ); }
	int ContentW() const { return m_scSize.w; }	// 滚动条画在列表右侧凹槽里，不占列表宽度
	int ColWidth() const { return ContentW() / 2; }
	int VisRows() const
	{
		int rh = RowHeight();
		return rh > 0 ? m_scSize.h / rh : 0;
	}
	int MaxOffset() const
	{
		int v = VisRows();
		int m = Count() - v;
		return m > 0 ? m : 0;
	}

	void ScrollRows( int steps )
	{
		m_iOffset += steps;
		if( m_iOffset < 0 ) m_iOffset = 0;
		if( m_iOffset > MaxOffset() ) m_iOffset = MaxOffset();
	}

	// 滚动条几何：底图在 list 面板（右缘 = m_scPos.x + m_scSize.w）与金属外框之间
	// 留了一条竖向凹槽，滚动条就画在这条凹槽里（约 19px 宽）
	int SbLeft() const { return m_scPos.x + m_scSize.w + (int)( 4 * uiStatic.scaleX ); }
	int SbRight() const { return SbLeft() + SbWidth(); }
	// 箭头抬进上下角后，滑块行程范围也要跟着收紧：上沿在上箭头下缘、下沿在下箭头上缘
	int SbTrackTop() const { return m_scPos.y - (int)( 2 * uiStatic.scaleY ); }
	int SbTrackBottom() const { return m_scPos.y + m_scSize.h - (int)( 27 * uiStatic.scaleY ); }
	int SbThumbH() const
	{
		int trackH = SbTrackBottom() - SbTrackTop();
		int rows = Count();
		int v = VisRows();
		if( rows <= v || trackH <= 0 ) return 0;

		int th = trackH * v / rows;
		if( th < 40 ) th = 40;
		if( th > trackH ) th = trackH;
		return th;
	}

	bool InUpArrow( int cx, int cy ) const
	{
		int aw = (int)( SB_ARROW * uiStatic.scaleX );
		return( cx >= SbLeft() && cx <= SbRight() && cy >= m_scPos.y - aw - 2 && cy < SbTrackTop() );
	}
	bool InDownArrow( int cx, int cy ) const
	{
		return( cx >= SbLeft() && cx <= SbRight() &&
			cy >= SbTrackBottom() && cy <= m_scPos.y + m_scSize.h );
	}
	bool InTrack( int cx, int cy ) const
	{
		return( cx >= SbLeft() && cx <= SbRight() &&
			cy >= SbTrackTop() && cy < SbTrackBottom() );
	}

	void ApplyThumb( int cy )
	{
		int trackH = SbTrackBottom() - SbTrackTop();
		int th = SbThumbH();
		int maxOffset = MaxOffset();

		if( trackH <= 0 || th <= 0 || maxOffset <= 0 ) return;

		int travel = trackH - th;
		int t = cy - SbTrackTop() - th / 2;

		if( t < 0 ) t = 0;
		if( t > travel ) t = travel;

		m_iOffset = t * maxOffset / travel;
	}

	bool Hit( int cx, int cy, int &row, int &col ) const
	{
		int rh = RowHeight();
		int cw = ColWidth();

		if( rh <= 0 || cw <= 0 ) return false;
		if( cx < m_scPos.x || cx >= m_scPos.x + ContentW() ) return false;
		if( cy < m_scPos.y || cy >= m_scPos.y + m_scSize.h ) return false;

		int vr = ( cy - m_scPos.y ) / rh;

		row = m_iOffset + vr;
		col = ( cx - m_scPos.x >= cw ) ? 1 : 0;

		return ( vr >= 0 && vr < VisRows() && row >= 0 && row < Count() );
	}

	void Activate( int row, int col );

	// 悬停高亮闸门：刚切到界面时光标还停在按钮/上次位置，此时不算悬停；
	// 只有光标真正移动过（触摸拖动/鼠标移动）才允许出现 ListEffect 高亮
public:
	static void DrawListEffect( int x, int y, int w, int h, unsigned int alpha )
	{
		// 悬停高亮（alpha 140）需要光标真的动过；选中高亮（alpha 255）不受限
		if( alpha < 200 && !g_bHoverArmed ) return;

		static HIMAGE hEff = 0;

		if( !hEff ) hEff = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/ListEffect.tga" );
		if( !hEff || w <= 0 || h <= 0 ) return;

		EngFuncs::PIC_Set( hEff, 255, 255, 255, alpha );
		EngFuncs::PIC_DrawTrans( Point( x, y ), Size( w, h ) );
	}

	void DrawScrollbar()
	{
		int trackH = SbTrackBottom() - SbTrackTop();
		int th = SbThumbH();
		int maxOffset = MaxOffset();

		if( th > 0 && maxOffset > 0 && trackH > 0 )
		{
			int travel = trackH - th;
			int thumbY = SbTrackTop();

			if( travel > 0 )
				thumbY += m_iOffset * travel / maxOffset;

			if( !m_hThumb ) m_hThumb = EngFuncs::PIC_Load( ART_THUMB );

			// 缩略条按 19px 居中
			int tw2 = (int)( 19 * uiStatic.scaleX );
			int tx2 = SbLeft() + ( SbWidth() - tw2 ) / 2;

			if( tw2 > 4 )
			{
				EngFuncs::PIC_Set( m_hThumb, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( tx2, thumbY ), Size( tw2, th ) );
			}
		}

		// 上下箭头：19x19，列内居中，上下各留 1px（素材实际在 UI_GNB 目录）
		int aw = (int)( 19 * uiStatic.scaleX );
		int ah = (int)( 19 * uiStatic.scaleY );
		int ax = SbLeft() + ( SbWidth() - aw ) / 2 + 0;	// 箭头回正

		bool upHot = InUpArrow( uiStatic.cursorX, uiStatic.cursorY );
		bool dnHot = InDownArrow( uiStatic.cursorX, uiStatic.cursorY );

		UI_DrawPic( Point( ax, m_scPos.y - (int)( 21 * uiStatic.scaleY ) ), Size( aw, ah ), uiColorWhite,
			upHot ? "gfx/shell/armory/UI_GNB/ScrollUpFocus.tga" : "gfx/shell/armory/UI_GNB/ScrollUpUp.tga", QM_DRAWNORMAL );

		UI_DrawPic( Point( ax, SbTrackBottom() - (int)( 8 * uiStatic.scaleY ) ), Size( aw, ah ), uiColorWhite,
			dnHot ? "gfx/shell/armory/UI_GNB/ScrollDownFocus.tga" : "gfx/shell/armory/UI_GNB/ScrollDownUp.tga", QM_DRAWNORMAL );
	}

	void Draw() override
	{
		int rh = RowHeight();
		int cw = ColWidth();
		int vrows = VisRows();

		// 按住列表拖动 = 连续滚行（和武器网格同一套触摸逻辑）
		// 面板盖住时不再拖动滚行（否则在面板上按下+滑动还能滚列表）
		if( g_bCursorDown && m_bHold && ( iFlags & QMF_HASMOUSEFOCUS ) && !g_bModalPanel )
		{
			m_flDrag += cursorDY;

			while( rh > 0 && m_flDrag >= rh )
			{
				m_flDrag -= rh;
				ScrollRows( -1 );
			}

			while( rh > 0 && m_flDrag <= -rh )
			{
				m_flDrag += rh;
				ScrollRows( 1 );
			}
		}

		if( m_bSliding && !g_bModalPanel )
			ApplyThumb( uiStatic.cursorY );

		int hovRow = -1, hovCol = -1;
		Hit( uiStatic.cursorX, uiStatic.cursorY, hovRow, hovCol );

		// 单元格悬停：左右两栏各自独立高亮（用 ListEffect.tga 描边，不再自绘矩形）
		if( hovRow >= 0 && hovCol >= 0 )
			DrawListEffect( m_scPos.x + hovCol * cw, m_scPos.y + ( hovRow - m_iOffset ) * rh + (int)( 1.95f * uiStatic.scaleY ), cw, rh, 140 );

		// 双网格：4 栏（名称/人数 ×2）
		int xName1 = m_scPos.x;
		int xCnt1 = m_scPos.x + (int)( ContentW() * 0.30f );
		int xName2 = m_scPos.x + cw;
		int xCnt2 = xName2 + (int)( ContentW() * 0.30f );

		// 服务器名带模式全称，默认字号会压到人数栏
		int fs = (int)( 13 * uiStatic.scaleY );

		for( int vr = 0; vr < vrows; vr++ )
		{
			int row = m_iOffset + vr;

			if( row >= Count() )
				break;

			for( int col = 0; col < 2; col++ )
			{
				Entry e = At( row, col );
				int nx = col ? xName2 : xName1;
				int cxv = col ? xCnt2 : xCnt1;
				int y = m_scPos.y + vr * rh;

				int ty = y + ( rh - fs ) / 2 + (int)( 2 * uiStatic.scaleY );

				UI_DrawString( font, Point( nx + (int)( 24 * uiStatic.scaleX ), ty ),
					Size( cxv - nx - (int)( 10 * uiStatic.scaleX ), fs ), e.name,
					PackRGBA( 232, 222, 198, 255 ), fs, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );

				unsigned int c2 = PackRGBA( 120, 220, 100, 255 );
				const char *st = "Good";

				if( e.status == 1 ) { c2 = PackRGBA( 250, 170, 60, 255 ); st = "Hot"; }
				else if( e.status == 2 ) { c2 = PackRGBA( 240, 80, 70, 255 ); st = "Full"; }

				UI_DrawString( font, Point( cxv, ty ),
					Size( (int)( ContentW() * 0.18f ), fs ), st,
					c2, fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );
			}
		}

		// 网格线：横线每行、竖线 4 栏
		unsigned int lineC = PackRGBA( 0, 0, 0, 110 );
		unsigned int lineHi = PackRGBA( 255, 255, 255, 28 );

		for( int vr = 0; vr <= vrows; vr++ )
		{
			int y = m_scPos.y + vr * rh;

			UI_FillRect( Point( m_scPos.x, y ), Size( ContentW(), 1 ), lineC );
			UI_FillRect( Point( m_scPos.x, y + 1 ), Size( ContentW(), 1 ), lineHi );
		}

		int vx[3] = { xCnt1, xName2, xCnt2 };

		for( int i = 0; i < 3; i++ )
		{
			UI_FillRect( Point( vx[i], m_scPos.y ), Size( 1, rh * vrows ), lineC );
			UI_FillRect( Point( vx[i] + 1, m_scPos.y ), Size( 1, rh * vrows ), lineHi );
		}

		// 选中单元格：只框住被点的那一格（左右可各自单独选中），同样用 ListEffect
		if( m_iSelRow >= m_iOffset && m_iSelRow < m_iOffset + vrows && m_iSelCol >= 0 && m_iSelCol < 2 )
			DrawListEffect( m_scPos.x + m_iSelCol * cw, m_scPos.y + ( m_iSelRow - m_iOffset ) * rh + (int)( 1.95f * uiStatic.scaleY ), cw, rh, 255 );

		DrawScrollbar();
	}

	const char *Key( int key, int down ) override;

	CMenuArmory *m_pPage;
	int m_iSelRow;
	int m_iSelCol;

	int m_iOffset;
	bool m_bHold;
	bool m_bSliding;
	float m_flDrag;
	int m_iPressY;
	int m_iPressRow;
	int m_iPressCol;
	float m_flLastTap;	// 上一次点击的 uiStatic.realTime，用于双击判定
	HIMAGE m_hThumb;
};

// ------------------------------------------------------------ ui_Channel 频道列表页
class CChannelPanel : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CChannelPanel() : m_hBg( 0 )
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	}

	void Draw() override
	{
		if( !m_hBg )
			m_hBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Channel/ChannelBG.tga" );

		if( !m_hBg )
		{
			UI_FillRect( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ), PackRGBA( 0, 0, 0, 255 ) );
			return;
		}

		EngFuncs::PIC_Set( m_hBg, 255, 255, 255, 255 );
		EngFuncs::PIC_Draw( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
	}

	HIMAGE m_hBg;
};

// 频道列表：13 行「频道 N + 负载条」，行高直接按底图 13 等分
class CChannelList : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CChannelList() : m_pPage( NULL ), m_iSel( -1 )
	{
		m_bHold = false;
		m_iPressY = 0;
		m_iPressRow = -1;
		m_flLastTap = 0;
		m_hBarBg = 0;
		m_hBar = 0;

		for( int i = 0; i < 13; i++ )
		{
			m_iLoad10[i] = 100;	// 10.0% 占位，真正显示时按频道房间数生成
			m_iBase10[i] = 100;
		}

		m_iLastLive = 0;

		SetCharSize( QM_SMALLFONT );
		iFlags = QMF_MOUSEONLY | QMF_SILENT;
	}

	static int Count() { return 13; }

	static const char *NameOf( int i )
	{
		static const char *names[13] =
		{
			"Channel 1", "Channel 2", "Channel 3", "Channel 4",
			"Channel 5", "Channel 6", "Channel 7", "Channel 8",
			"Channel 9", "Channel 10", "Channel 11", "Channel 12",
			"Channel 13"
		};

		if( i < 0 || i >= 13 ) return "";
		return names[i];
	}

	// 频道种子：和第三界面 Build 用同一个公式，频道 -> 房间数是确定的
	static unsigned int SeedOf( int ch )
	{
		unsigned int s = (unsigned int)( ch + 1 ) * 2654435761u + 0x9E3779B9u;
		return s ? s : 1u;
	}

	// 该频道有多少个房间（1~32）：进度条越长 = 房间越多，两者严格对应
	static int RoomsIn( int ch )
	{
		unsigned int s = SeedOf( ch );
		s = s * 1103515245u + 12345u;
		return 1 + (int)( ( s >> 16 ) % 32u );
	}

	// 负载百分比由房间数换算：1 房≈7%，32 房=100%（85% 以上自动走红色 bar3）
	static int LoadOf( int ch )
	{
		int n = RoomsIn( ch );
		int load = 4 + n * 96 / 32;
		if( load > 100 ) load = 100;
		if( load < 4 ) load = 4;
		return load;
	}

	// 进频道页 / 点刷新：按房间数生成基准负载（0.1% 精度，1~1000）
	void Randomize()
	{
		for( int i = 0; i < 13; i++ )
		{
			m_iBase10[i] = LoadOf( i ) * 10;
			m_iLoad10[i] = m_iBase10[i];	// 至少 0.1%，空频道也不会是 0
			if( m_iLoad10[i] < 1 ) m_iLoad10[i] = 1;
		}

		m_iLastLive = 0;
	}

	static unsigned int Hash32( unsigned int x )
	{
		x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
		return x;
	}

	// 频道人数实时变动：有人退出/加入，进度条在基准附近上下浮动
	void TickLive()
	{
		unsigned int now = uiStatic.realTime;

		if( !m_iLastLive ) m_iLastLive = now;
		if( now - m_iLastLive < 1200 ) return;
		m_iLastLive = now;

		for( int i = 0; i < 13; i++ )
		{
			unsigned int h = Hash32( now * 2246822519u + (unsigned int)i * 3266489917u );

			if( ( h % 100u ) >= 45u ) continue;		// 这个频道这次没人进出

			int step = 1 + (int)( ( h >> 8 ) % 12u );	// 0.1%~1.2%
			if( h & 0x8000u ) step = -step;

			m_iLoad10[i] += step;

			// 空/满钳位，并且只在房间数基准 ±10% 内浮动（保证条长仍和房间数对应）
			int lo = m_iBase10[i] - 100;
			int hi = m_iBase10[i] + 100;

			if( lo < 1 ) lo = 1;
			if( hi > 1000 ) hi = 1000;

			if( m_iLoad10[i] < lo ) m_iLoad10[i] = lo;
			if( m_iLoad10[i] > hi ) m_iLoad10[i] = hi;
		}
	}

	int RowHeight() const
	{
		int rh = m_scSize.h / 13;
		return rh > 0 ? rh : 1;
	}

	bool Hit( int cx, int cy, int &row ) const
	{
		if( cx < m_scPos.x || cx >= m_scPos.x + m_scSize.w ) return false;
		if( cy < m_scPos.y || cy >= m_scPos.y + m_scSize.h ) return false;

		row = ( cy - m_scPos.y ) / RowHeight();

		return ( row >= 0 && row < 13 );
	}

	void LoadArt()
	{
		if( !m_hBarBg ) m_hBarBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/bar2_BG.tga" );
		if( !m_hBar ) m_hBar = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/bar2.tga" );
		if( !m_hBarRed ) m_hBarRed = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/bar3.tga" );
	}

	void Draw() override
	{
		int rh = RowHeight();

		// 频道负载实时刷新（有人退出/加入某个频道）
		TickLive();

		LoadArt();

		// 尺寸异常（例如某些分辨率下高度太小时）直接不画，避免除零/负尺寸
		if( m_scSize.w <= 0 || m_scSize.h <= 0 || rh <= 2 )
			return;

		int hovRow = -1;
		Hit( uiStatic.cursorX, uiStatic.cursorY, hovRow );

		if( hovRow >= 0 && hovRow < 13 )
			CServerMode::DrawListEffect( m_scPos.x, m_scPos.y + hovRow * rh, m_scSize.w, rh, 140 );

		int textX = m_scPos.x + (int)( 15 * uiStatic.scaleX );
		int textW = (int)( 220 * uiStatic.scaleX );
		int bx = m_scPos.x + (int)( 492 * uiStatic.scaleX );
		int bw = (int)( 144 * uiStatic.scaleX );
		int bh = (int)( 16 * uiStatic.scaleY );

		if( bw < 8 ) bw = 8;
		if( bh < 4 ) bh = 4;

		for( int i = 0; i < 13; i++ )
		{
			int y = m_scPos.y + i * rh;

			UI_DrawString( font, Point( textX, y ), Size( textW, rh ), NameOf( i ),
				PackRGBA( 232, 222, 198, 255 ), m_scChSize, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );

			int by = y + ( rh - bh ) / 2;

			if( m_hBarBg )
			{
				EngFuncs::PIC_Set( m_hBarBg, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( bx, by ), Size( bw, bh ) );
			}

			// 负载按 0.1% 计（1~1000）：空频道也留 0.1% 的一丝长度
			int load10 = m_iLoad10[i];

			if( load10 < 0 ) load10 = 0;
			if( load10 > 1000 ) load10 = 1000;

			int fw = bw * load10 / 1000;

			if( load10 > 0 && fw < 2 ) fw = 2;
			if( fw > bw ) fw = bw;

			int fh = bh - 4;

			// 太窄就不画（宽高必须为正，否则引擎绘制会出问题）
			// 同一格只画一条：85% 以上用红色素材 bar3.tga，否则蓝色 bar2.tga
			if( fw >= 2 && fh > 1 )
			{
				HIMAGE hFill = ( load10 >= 850 && m_hBarRed ) ? m_hBarRed : m_hBar;

				if( hFill )
				{
					int drawW = fw - 2;
					if( drawW < 1 ) drawW = 1;

					EngFuncs::PIC_Set( hFill, 255, 255, 255, 255 );
					EngFuncs::PIC_DrawTrans( Point( bx + 1, by + 2 ), Size( drawW, fh ) );
				}
			}
		}

		if( m_iSel >= 0 && m_iSel < 13 )
			CServerMode::DrawListEffect( m_scPos.x, m_scPos.y + m_iSel * rh, m_scSize.w, rh, 255 );
	}

	void Activate( int row );
	const char *Key( int key, int down ) override;

	CMenuArmory *m_pPage;
	int m_iSel;

	bool m_bHold;
	int m_iPressY;
	int m_iPressRow;
	float m_flLastTap;
	HIMAGE m_hBarBg;
	HIMAGE m_hBar;
	HIMAGE m_hBarRed;
	int m_iLoad10[13];		// 频道负载，单位 0.1%（1 = 0.1%，1000 = 100%）
	int m_iBase10[13];		// 该频道按房间数算出的基准值，实时波动只在这个基准附近
	unsigned int m_iLastLive = 0;
};


// ------------------------------------------------------------ room list (ui_RoomList 房间列表页)
// 全屏底图（LobbyBG 上已经烤好了表头和网格）
class CRoomPanel : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CRoomPanel() : m_hBg( 0 )
	{
		iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	}

	void Draw() override
	{
		if( !m_hBg )
			m_hBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_RoomList/LobbyBG.tga" );

		if( !m_hBg )
		{
			UI_FillRect( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ), PackRGBA( 0, 0, 0, 255 ) );
			return;
		}

		EngFuncs::PIC_Set( m_hBg, 255, 255, 255, 255 );
		EngFuncs::PIC_Draw( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
	}

	HIMAGE m_hBg;
};

// 地图图标：gfx/shell/armory/mapicon/<bsp 同名>.tga
// 例：#WANJUCHENGBAO.bsp -> mapicon/#WANJUCHENGBAO.tga（兜底试全小写 / 仅首字母大写）
static HIMAGE CF_LoadMapIcon( const char *mapName, char *usedPath, int usedSize )
{
	if( usedPath && usedSize > 0 ) usedPath[0] = 0;
	if( !mapName || !mapName[0] ) return 0;

	const char *s = mapName;
	const char *slash = strrchr( s, '/' );	if( slash ) s = slash + 1;
	const char *bslash = strrchr( s, '\\' );	if( bslash ) s = bslash + 1;

	char base[64];
	Q_strncpy( base, s, sizeof( base ) );

	char *dot = strrchr( base, '.' );
	if( dot && !stricmp( dot, ".bsp" )) *dot = 0;

	char low[64], cap[64], path[128];
	HIMAGE h;

	// 1) 原名
	snprintf( path, sizeof( path ), "gfx/shell/armory/mapicon/%s.tga", base );
	if(( h = EngFuncs::PIC_Load( path ) ))
	{
		if( usedPath ) Q_strncpy( usedPath, path, usedSize );
		return h;
	}

	// 2) 全小写
	Q_strncpy( low, base, sizeof( low ) );
	for( char *c = low; *c; c++ ) *c = (char)tolower( *c );

	snprintf( path, sizeof( path ), "gfx/shell/armory/mapicon/%s.tga", low );
	if(( h = EngFuncs::PIC_Load( path ) ))
	{
		if( usedPath ) Q_strncpy( usedPath, path, usedSize );
		return h;
	}

	// 3) 只把第一个字母大写（资源里是 #Wanjuchengbao.tga 这种写法）
	Q_strncpy( cap, low, sizeof( cap ) );
	char *c0 = cap + (( cap[0] == '#' ) ? 1 : 0 );
	if( *c0 ) *c0 = (char)toupper( *c0 );

	snprintf( path, sizeof( path ), "gfx/shell/armory/mapicon/%s.tga", cap );
	if(( h = EngFuncs::PIC_Load( path ) ))
	{
		if( usedPath ) Q_strncpy( usedPath, path, usedSize );
		return h;
	}

	return 0;
}

// 左侧「房间信息」面板：底板 + 地图预览 + 四个英文字段
class CRoomInfo : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CRoomInfo() : m_hBg( 0 ), m_hMap( 0 ) { iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT; }

	void SetInfo( const char *map, const char *mode, const char *target, const char *host )
	{
		Q_strncpy( m_szMap, map ? map : "", sizeof( m_szMap ) );
		Q_strncpy( m_szMode, mode ? mode : "", sizeof( m_szMode ) );
		Q_strncpy( m_szTarget, target ? target : "", sizeof( m_szTarget ) );
		Q_strncpy( m_szHost, host ? host : "", sizeof( m_szHost ) );
	}

	void Draw() override
	{
		if( !m_hBg )
			m_hBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_RoomList/RoomInfoBG.tga" );

		if( m_hBg )
		{
			EngFuncs::PIC_Set( m_hBg, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( m_scPos, m_scSize );
		}

		int fs = (int)( 13 * uiStatic.scaleY );

		// 标签右侧补回动态值：地图名 / 游戏模式（与房间表同一行数据）
		int vx = m_scPos.x + (int)( m_scSize.w * 0.48f );
		int tw = (int)( m_scSize.w * 0.46f );
		const char *vals[2] = { m_szMap, m_szMode };
		float fy[2] = { 0.567f, 0.655f };	// 与 RoomInfoBG 上烤好的中文标签对齐

		for( int i = 0; i < 2; i++ )
		{
			int y = m_scPos.y + (int)( m_scSize.h * fy[i] ) - (int)( 8 * uiStatic.scaleY );

			UI_DrawString( font, Point( vx, y ), Size( tw, fs ), vals[i],
				PackRGBA( 232, 222, 198, 255 ), fs, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );
		}

		// 地图预览：RoomInfoBG 顶部那块空窗（原图 260x248 内力窗 20..227 / 35..116，贴内沿不压边框）
		if( strcmp( m_szIconKey, m_szMap ) != 0 )
		{
			Q_strncpy( m_szIconKey, m_szMap, sizeof( m_szIconKey ) );
			m_szIconPath[0] = 0;
			m_hMap = CF_LoadMapIcon( m_szMap, m_szIconPath, sizeof( m_szIconPath ) );
		}

		if( m_hMap )
		{
			// RoomInfoBG 内窗 260x248 的 20..227 / 35..116（cf-mapicon2 版本）
			int x0 = m_scPos.x + (int)( m_scSize.w * 20.0f / 260.0f );
			int x1 = m_scPos.x + (int)( m_scSize.w * 227.0f / 260.0f ) + 1;
			int y0 = m_scPos.y + (int)( m_scSize.h * 35.0f / 248.0f );
			int y1 = m_scPos.y + (int)( m_scSize.h * 116.0f / 248.0f ) + 1;

			EngFuncs::PIC_Set( m_hMap, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( x0, y0 ), Size( x1 - x0, y1 - y0 ) );
		}
	}

	HIMAGE m_hBg, m_hMap;
	char m_szMap[32], m_szMode[32], m_szTarget[16], m_szHost[24];
	char m_szIconKey[32], m_szIconPath[128];	// 地图预览：按 bsp 名加载 mapicon/<名>.tga
};

// 房间列表：与 LobbyBG 烤好的表头对齐的 6 栏表格
// 是否以房主身份进的房间（创建房间 = 房主，按钮变「开始游戏」）
static bool g_bRoomHost = false;

// 「创建房间」面板确定后的房间设定（房主开局时套用）
static bool g_bCreatedRoom = false;
// 真实 bot 名字：取自游戏 cstrike/BotProfile.db 的 82 个 profile 名（进游戏后记分板上就是这些名字）
static const char *s_botNames[] =
{
	"Gunner", "Kurt", "Ringo", "Tyler", "Dan", "Jeff", "Ted",
	"Chris", "Colin", "Doug", "Gary", "Grant", "Greg", "Jerry",
	"Jon", "Keith", "Mark", "Matt", "Nate", "Paul", "Scott",
	"Steve", "Tom", "Yahn", "Alfred", "Bill", "Brandon", "Dean",
	"Dustin", "Ethan", "Harold", "Henry", "Irving", "Jason", "Josh",
	"Martin", "Nick", "Norm", "Orin", "Pat", "Perry", "Ron",
	"Shawn", "Tim", "Will", "Wyatt", "Albert", "Allen", "Bert",
	"Bob", "Cecil", "Clarence", "Elliot", "Elmer", "Ernie", "Eugene",
	"Fergus", "Ferris", "Frank", "Frasier", "Fred", "George", "Graham",
	"Harvey", "Irwin", "Lester", "Marvin", "Neil", "Niles", "Oliver",
	"Opie", "Toby", "Ulric", "Ulysses", "Uri", "Waldo", "Wally",
	"Walt", "Wesley", "Yanni", "Yogi", "Yuri"
};
static const int s_nBotNames = (int)( sizeof( s_botNames ) / sizeof( s_botNames[0] ) );

static char g_szCrName[32] = "CF ROOM";
static char g_szCrMode[32] = "Classic";
static char g_szCrCode[8]  = "none";
static char g_szCrPass[24] = "";
static char g_szCrMap[32]  = "";
static int  g_iCrPlayers = 32;
static int  g_iCrBots = 0;			// 房主设置的 BOT 数量（旧界面 BOT Quota）
static int  g_iCrRule = 0;			// 0=按胜场 1=按时间
static int  g_iCrTarget = 3;
static bool g_bCrSpectate = true;

// 用 maps.lst（引擎扫设备 maps 目录生成的真文件名）原名匹配：
// 忽略 '#' 前缀、忽略大小写，命中的那条就是磁盘上的真实文件名
static bool ResolveMapName( const char *mapName, char *out, int outSize )
{
	out[0] = 0;

	if( !mapName || !mapName[0] ) return false;

	const char *want = ( mapName[0] == '#' ) ? mapName + 1 : mapName;

	EngFuncs::CreateMapsList( TRUE );

	char *afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL );

	if( !afile ) return false;

	char token[256];
	char *pfile = afile;
	bool found = false;

	while( ( pfile = EngFuncs::COM_ParseFile( pfile, token )) != NULL )
	{
		const char *t = ( token[0] == '#' ) ? token + 1 : token;

		if( !stricmp( t, want ) )
		{
			Q_strncpy( out, token, outSize );
			found = true;
			break;
		}

		// 每两行一组（文件名 + 描述），跳过描述行
		pfile = EngFuncs::COM_ParseFile( pfile, token );
		if( !pfile ) break;
	}

	EngFuncs::COM_FreeFile( afile );

	return found;
}

// 开图前把仓库菜单收掉（函数体在 CMenuArmory 定义之后）
static void ArmoryStartGameHide( void );

// 开始游戏前先弹「ENTERING THE GAME, PLEASE WAIT A MOMENT.」（函数体在后面）
static void ArmoryBeginStartGame( const char *map, int bots );

static void StartGameFromRoom( const char *mapName, int joinBots = -1 )
{
	if( !mapName || !mapName[0] ) return;

	char real[64];

	// 先用 maps.lst 原名命中（带不带 '#'、大小写都能对上）
	if( !ResolveMapName( mapName, real, sizeof( real ) ) )
	{
		// 兜底：去掉 '#' 转小写
		int k = 0;
		const char *p = ( mapName[0] == '#' ) ? mapName + 1 : mapName;

		for( ; p[k] && k < 63; k++ )
			real[k] = (char)tolower( p[k] );

		real[k] = 0;
	}

	// ---- 和旧界面 Create Game 一样：先把 server 参数写进 cvar ----
	int maxp = 32;
	int bots = 0;

	if( g_bCreatedRoom )
	{
		maxp = ( g_iCrPlayers > 0 ) ? g_iCrPlayers : 32;
		bots = ( g_iCrBots > 0 ) ? g_iCrBots : 0;
		if( bots > 31 ) bots = 31;

		EngFuncs::CvarSetString( "hostname", g_szCrName );
		EngFuncs::CvarSetString( "sv_password", g_szCrPass );
		EngFuncs::CvarSetValue( "mp_allowspectators", g_bCrSpectate ? 1.0f : 0.0f );
		EngFuncs::CvarSetString( "mp_gamemode", g_szCrCode );

		if( g_iCrRule == 0 )
			EngFuncs::CvarSetValue( "mp_winlimit", (float)g_iCrTarget );
		else
			EngFuncs::CvarSetValue( "mp_timelimit", (float)g_iCrTarget );
	}
	else
	{
		// 加入别人的房间：本地没有真服务器，用 BOT 顶替房里的其他人
		bots = ( joinBots > 0 ) ? joinBots : 0;
		if( bots > 31 ) bots = 31;
	}

	EngFuncs::CvarSetValue( "deathmatch", 1.0f );
	EngFuncs::CvarSetString( "defaultmap", real );
	EngFuncs::CvarSetValue( "sv_nat", 0.0f );
	EngFuncs::CvarSetValue( "pausable", 1.0f );
	EngFuncs::CvarSetValue( "maxplayers", (float)maxp );
	EngFuncs::CvarSetValue( "bot_quota", (float)bots );
	EngFuncs::CvarSetValue( "bot_quota_mode", 0.0f );

	// 房间页选的阵营：交给 cl_dll 在进图后自动 jointeam，落到真正的潜伏者/保卫者
	EngFuncs::CvarSetValue( "cf_join_team", (float)g_iRoomJoinTeam );

	EngFuncs::PlayBackgroundTrack( NULL, NULL );

	// 关掉仓库菜单，回到游戏的正常流程（否则新界面会挂在菜单栈里影响开图）
	ArmoryStartGameHide();

	// 已有 server 在跑：先正常关掉，避免旧局残留（和旧界面同一套判断）
	if( EngFuncs::GetCvarFloat( "host_serverstate" ) )
	{
		if( EngFuncs::GetCvarFloat( "maxplayers" ) == 1.0f )
			EngFuncs::HostEndGame( "end of the game" );
		else
			EngFuncs::HostEndGame( "starting new server" );
	}

	// 写 listenserver 配置并 exec，再重设 maxplayers（旧界面就是这么干的）
	EngFuncs::WriteServerConfig( EngFuncs::GetCvarString( "lservercfgfile" ) );

	char cmd[128], cmd2[256];

	snprintf( cmd, sizeof( cmd ), "exec %s\n", EngFuncs::GetCvarString( "lservercfgfile" ) );
	EngFuncs::ClientCmd( TRUE, cmd );

	// listenserver.cfg 里的旧值可能把 maxplayers 改回去
	EngFuncs::CvarSetValue( "maxplayers", (float)maxp );

	Com_EscapeCommand( cmd2, real, 256 );

	// 和旧界面完全同一条启动命令：endgame -> 进度界面 -> 等三帧 -> 设人数 -> latch -> map
	snprintf( cmd, sizeof( cmd ),
		"endgame;menu_connectionprogress localserver;wait;wait;wait;maxplayers %i;latch;map %s\n", maxp, cmd2 );

	EngFuncs::ClientCmd( FALSE, cmd );
}

static void RoomEnterGameRoom( void );

class CRoomList : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CRoomList() : m_pPage( NULL ), m_iSel( -1 ), m_iHover( -1 ), m_hEff( 0 ), m_flLastClick( 0 ), m_iLastRow( -1 )
	{
		SetCharSize( QM_SMALLFONT );
		iFlags = QMF_MOUSEONLY | QMF_SILENT;
	}

	static int Count() { return 13; }

	struct Room { int num; const char *name; const char *mode; const char *map; char players[8]; int status; int cur, cap; };

	// 地图名直接来自设备 maps 目录：CreateMapsList 生成 maps.lst，再解析成名字表
	static char g_szRoomMap[64][32];
	static int g_iRoomMapCount;

	static void BuildMaps()
	{
		static bool done = false;

		if( done ) return;
		done = true;
		g_iRoomMapCount = 0;

		if( !EngFuncs::CreateMapsList( TRUE ) )
			return;

		char *afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL );
		if( !afile ) return;

		char *pfile = afile;
		char token[256];

		while( ( pfile = EngFuncs::COM_ParseFile( pfile, token )) != NULL )
		{
			if( g_iRoomMapCount >= 64 ) break;

			// 每两行为一组：地图名 + 描述，只取名字
			int k = 0;
			for( ; token[k] && k < 31; k++ )
				g_szRoomMap[g_iRoomMapCount][k] = (char)toupper( token[k] );

			g_szRoomMap[g_iRoomMapCount][k] = 0;
			g_iRoomMapCount++;

			// 跳过描述行
			pfile = EngFuncs::COM_ParseFile( pfile, token );
			if( !pfile ) break;
		}

		EngFuncs::COM_FreeFile( afile );

		// maps.lst 不可用时至少留一个占位，避免除零
		if( g_iRoomMapCount <= 0 )
		{
			strcpy( g_szRoomMap[0], "DE_DUST2" );
			g_iRoomMapCount = 1;
		}
	}

	static const char *MapAt( int i )
	{
		BuildMaps();
		if( g_iRoomMapCount <= 0 ) return "UNKNOWN";
		return g_szRoomMap[i % g_iRoomMapCount];
	}

	static unsigned int Rand( unsigned int &s )
	{
		s = s * 1103515245u + 12345u;
		return( s >> 16 );
	}

	// 每个频道各自一套房间表：房间数 1~32（与频道页进度条同源）、房间号 1~32 打乱
	// modeIdx = 界面1选中的模式，该频道房间以这个模式为主
	void Build( int channel, int modeIdx = -1 )
	{
		static const char *names[20] =
		{
			"ZOMBIE FEAR", "SKILL & TACTICS", "ONLY THE STRONG SURVIVE", "WEAPON EXPERTS",
			"FIGHTING", "SNIPER ONLY", "CROSS FIRE", "TEAM BATTLE",
			"NIGHT MISSION", "BOSS HUNT", "DEADLY ZONE", "FINAL ROUND",
			"GHOST CITY", "IRON FIST", "BREAK OUT", "LAST STAND",
			"NO MERCY", "DESERT STORM", "COLD BLOOD", "OVERDRIVE"
		};

		BuildMaps();	// 先拿到 maps 目录里的真实地图名

		unsigned int seed = (unsigned int)( channel + 1 ) * 2654435761u + 0x9E3779B9u;
		if( seed == 0 ) seed = 1;

		// 行数与频道页进度条共用 CChannelList::RoomsIn：条越长，房间越多
		m_iCount = CChannelList::RoomsIn( channel );
		if( m_iCount < 1 ) m_iCount = 1;
		if( m_iCount > 32 ) m_iCount = 32;

		// 模式参与种子：同一频道换模式，房间名/地图/人数排列全部换一套
		if( modeIdx >= 0 )
			seed ^= (unsigned int)( modeIdx + 1 ) * 2654435761u + 0x85EBCA6Bu;

		int nums[32];
		for( int i = 0; i < 32; i++ ) nums[i] = i + 1;
		for( int i = 31; i > 0; i-- )
		{
			int j = (int)( Rand( seed ) % (unsigned int)( i + 1 ) );
			int t = nums[i]; nums[i] = nums[j]; nums[j] = t;
		}

		for( int i = 0; i < m_iCount; i++ )
		{
			Room &r = m_rooms[i];
			r.num = nums[i];
			r.name = names[Rand( seed ) % 20u];
			// 以界面1选中的模式为主（约七成），其余混入别的模式
			{
				int pick = (int)( Rand( seed ) % 100u );
				if( modeIdx >= 0 && modeIdx < 8 && pick < 72 )
					r.mode = g_szArmoryModeNames[modeIdx];
				else
					r.mode = g_szArmoryModeNames[Rand( seed ) % 8u];
			}
			r.map = MapAt( (int)( Rand( seed ) % (unsigned int)g_iRoomMapCount ) );

			// 人数按模式定：个人竞技 / 生化是 16 人房；爆破 / 团队 / 其它是 5~8 人房
			// 爆头战/狙击战这类小房间按 8 人算，个人竞技(dm) 与生化(zb*) 才上 16
			const char *code = CodeOf( r.mode );
			bool big = ( !strcmp( code, "dm" ) || !strcmp( code, "zb1" ) || !strcmp( code, "zb3" ) ||
				!strcmp( code, "zbs" ) || !strcmp( code, "zbb" ) );

			int cap, cur;
			if( big )
			{
				cap = 16;
				cur = 1 + (int)( Rand( seed ) % 16u );		// 1/16 ~ 16/16
			}
			else
			{
				cap = 5 + (int)( Rand( seed ) % 4u );		// 5 ~ 8
				cur = 5 + (int)( Rand( seed ) % (unsigned int)( cap - 4 ) );	// 5/cap ~ cap/cap
				if( cur < 5 ) cur = 5;
			}
			r.cap = cap;
			r.cur = cur;
			snprintf( r.players, sizeof( r.players ), "%d/%d", cur, cap );

			// 状态只有两种：等候中(0) / 游戏中(1)；满不满看人数，不再单设 FULL
			// 满员房里多数是游戏中（少数还在等候中，这种仍可加入）
			r.status = ( cur >= cap ) ? ( ( (int)( Rand( seed ) % 100u ) < 60 ) ? 1 : 0 )
									: (int)( Rand( seed ) % 2u );
		}

		m_iOffset = 0;
		m_iSel = 0;
		m_bPicked = false;
		m_iLock = -1;		// 换频道/换服务器后，之前锁住的房间作废
		ResetLive();
	}

	static Room Empty()
	{
		Room r;
		memset( &r, 0, sizeof( r ) );
		r.mode = "Classic";
		return r;
	}

	// 人数实时变化：每隔约 1 秒随机有人进出，界面3的 PLRS 列与进入后的界面4共用这一份数据
	static unsigned int Mix32( unsigned int x )
	{
		x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
		return x;
	}

	void ResetLive()
	{
		m_iLastLive = 0;
	}

	void TickLive()
	{
		unsigned int now = uiStatic.realTime;

		if( !m_iLastLive ) m_iLastLive = now;
		if( now - m_iLastLive < 1000 ) return;
		m_iLastLive = now;

		for( int i = 0; i < m_iCount; i++ )
		{
			if( i == m_iLock ) continue;		// 自己已经进去的那间房不再随机进出人
			Room &r = m_rooms[i];
			if( r.cap <= 0 ) continue;

			unsigned int h = Mix32( now * 2654435761u + (unsigned int)i * 2246822519u );
			int act = (int)( h % 100u );

			if( act < 14 && r.cur < r.cap )
			{
				r.cur++;						// 有人加入（顺带把状态往游戏中推）
			}
			
			else if( act >= 14 && act < 26 && r.cur > 1 ) r.cur--;	// 有人离开
			else continue;

			snprintf( r.players, sizeof( r.players ), "%d/%d", r.cur, r.cap );
		}
	}

	Room At( int i ) const
	{
		if( m_iCount <= 0 ) return Empty();
		if( i < 0 ) i = 0;
		if( i >= m_iCount ) i = m_iCount - 1;
		return m_rooms[i];
	}

	// 与 CreateGame.cpp 一致的模式代码
	static const char *CodeOf( const char *name )
	{
		return ModeCodeOf( name );
	}

	int RowHeight() const
	{
		int rh = m_scSize.h / 13;
		return rh > 0 ? rh : 1;
	}

	int VisRows() const
	{
		int rh = RowHeight();
		return rh > 0 ? ( m_scSize.h / rh ) : 0;
	}

	int MaxOffset() const
	{
		int v = VisRows();
		return( m_iCount > v ) ? ( m_iCount - v ) : 0;
	}

	void ScrollRows( int steps )
	{
		m_iOffset += steps;
		if( m_iOffset < 0 ) m_iOffset = 0;
		if( m_iOffset > MaxOffset() ) m_iOffset = MaxOffset();
	}

	bool Hit( int cx, int cy, int &row ) const
	{
		if( cx < m_scPos.x || cx >= m_scPos.x + m_scSize.w ) return false;
		if( cy < m_scPos.y || cy >= m_scPos.y + m_scSize.h ) return false;

		int vr = ( cy - m_scPos.y ) / RowHeight();
		row = m_iOffset + vr;

		return( vr >= 0 && vr < VisRows() && row >= 0 && row < m_iCount );
	}

	void DrawEff( int y, unsigned int alpha )
	{
		if( alpha < 200 && !g_bHoverArmed ) return;

		if( !m_hEff ) m_hEff = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/ListEffect.tga" );
		if( !m_hEff ) return;

		// ListEffect.tga 的描边比行文字偏上，整体下压几像素对齐
		y += (int)( 4 * uiStatic.scaleY );

		EngFuncs::PIC_Set( m_hEff, 255, 255, 255, alpha );
		EngFuncs::PIC_DrawTrans( Point( m_scPos.x, y ), Size( m_scSize.w, RowHeight() ) );
	}

	// 右侧下拉条：与第一界面同一套素材（LargeScrollbarUp + ScrollUp/Down）
	int SbLeft() const { return m_scPos.x + m_scSize.w + (int)( 8 * uiStatic.scaleX ); }
	int SbWidth() const { return (int)( SB_W * uiStatic.scaleX ); }
	int SbTrackTop() const { return m_scPos.y - (int)( 2 * uiStatic.scaleY ); }
	int SbTrackBottom() const { return m_scPos.y + m_scSize.h - (int)( SB_ARROW * uiStatic.scaleY ); }
	int SbThumbH() const
	{
		int trackH = SbTrackBottom() - SbTrackTop();
		int v = VisRows();
		if( m_iCount <= v || trackH <= 0 ) return 0;

		int th = trackH * v / m_iCount;
		if( th < 24 ) th = 24;
		if( th > trackH ) th = trackH;
		return th;
	}

	bool InUpArrow( int cx, int cy ) const
	{
		int aw = (int)( SB_ARROW * uiStatic.scaleX );
		return( cx >= SbLeft() && cx <= SbLeft() + SbWidth() && cy >= m_scPos.y && cy < SbTrackTop() );
	}

	bool InDownArrow( int cx, int cy ) const
	{
		return( cx >= SbLeft() && cx <= SbLeft() + SbWidth() &&
			cy >= SbTrackBottom() && cy <= m_scPos.y + m_scSize.h );
	}

	bool InTrack( int cx, int cy ) const
	{
		return( cx >= SbLeft() && cx <= SbLeft() + SbWidth() &&
			cy >= SbTrackTop() && cy < SbTrackBottom() );
	}

	void ApplyThumb( int cy )
	{
		int trackH = SbTrackBottom() - SbTrackTop();
		int th = SbThumbH();
		int maxOffset = MaxOffset();

		if( trackH <= 0 || th <= 0 || maxOffset <= 0 ) return;

		int travel = trackH - th;
		int t = cy - SbTrackTop() - th / 2;

		if( t < 0 ) t = 0;
		if( t > travel ) t = travel;

		m_iOffset = t * maxOffset / travel;
	}

	void DrawScrollbar()
	{
		int trackH = SbTrackBottom() - SbTrackTop();
		int th = SbThumbH();
		int maxOffset = MaxOffset();

		if( th > 0 && maxOffset > 0 && trackH > 0 )
		{
			int travel = trackH - th;
			int thumbY = SbTrackTop();

			if( travel > 0 )
				thumbY += m_iOffset * travel / maxOffset;

			if( !m_hThumb ) m_hThumb = EngFuncs::PIC_Load( ART_THUMB );

			int tw2 = (int)( 19 * uiStatic.scaleX );
			int tx2 = SbLeft() + ( SbWidth() - tw2 ) / 2;

			if( tw2 > 4 )
			{
				EngFuncs::PIC_Set( m_hThumb, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( tx2, thumbY ), Size( tw2, th ) );
			}
		}

		int aw = (int)( 19 * uiStatic.scaleX );
		int ah = (int)( 19 * uiStatic.scaleY );
		int ax = SbLeft() + ( SbWidth() - aw ) / 2 + 0;	// 箭头回正

		bool upHot = InUpArrow( uiStatic.cursorX, uiStatic.cursorY );
		bool dnHot = InDownArrow( uiStatic.cursorX, uiStatic.cursorY );

		UI_DrawPic( Point( ax, m_scPos.y - (int)( 21 * uiStatic.scaleY ) ), Size( aw, ah ), uiColorWhite,
			upHot ? "gfx/shell/armory/UI_GNB/ScrollUpFocus.tga" : "gfx/shell/armory/UI_GNB/ScrollUpUp.tga", QM_DRAWNORMAL );

		UI_DrawPic( Point( ax, SbTrackBottom() + (int)( 1 * uiStatic.scaleY ) ), Size( aw, ah ), uiColorWhite,
			dnHot ? "gfx/shell/armory/UI_GNB/ScrollDownFocus.tga" : "gfx/shell/armory/UI_GNB/ScrollDownUp.tga", QM_DRAWNORMAL );
	}

	void Draw() override
	{
		int rh = RowHeight();
		int w = m_scSize.w;
		int vrows = VisRows();

		// 房间人数实时变动（PLRS 列随之刷新）
		TickLive();

		// 6 栏边界（与重画后的 LobbyBG 表头一致）
		float fx[7] = { 0.0f, 0.0707f, 0.4404f, 0.6808f, 0.8101f, 0.8949f, 1.0f };

		// 按住列表拖动 = 连续滚行
		if( g_bCursorDown && m_bHold && ( iFlags & QMF_HASMOUSEFOCUS ) )
		{
			m_flDrag += cursorDY;

			while( rh > 0 && m_flDrag >= rh )
			{
				m_flDrag -= rh;
				ScrollRows( -1 );
			}

			while( rh > 0 && m_flDrag <= -rh )
			{
				m_flDrag += rh;
				ScrollRows( 1 );
			}
		}

		if( m_bSliding )
			ApplyThumb( uiStatic.cursorY );

		m_iHover = -1;
		int hovRow;

		// 面板（创建房间 / 快速加入）盖在上面时，列表视为完全被挡住
		if( !g_bModalPanel && m_iCount > 0 && Hit( uiStatic.cursorX, uiStatic.cursorY, hovRow ) )
			m_iHover = hovRow;

		if( m_iHover >= 0 )
			DrawEff( m_scPos.y + ( m_iHover - m_iOffset ) * rh, 140 );

		if( m_iSel >= m_iOffset && m_iSel < m_iOffset + vrows && m_iSel < m_iCount )
			DrawEff( m_scPos.y + ( m_iSel - m_iOffset ) * rh, 255 );

		// 表内字号单独缩小：默认 QM_SMALLFONT 太宽，长模式名/房间名会互相压
		int fs = (int)( 13 * uiStatic.scaleY );

		for( int vr = 0; vr < vrows; vr++ )
		{
			int i = m_iOffset + vr;

			if( i >= m_iCount )
				break;

			Room r = At( i );
			int y = m_scPos.y + vr * rh + ( rh - fs ) / 2;

			char num[8];
			snprintf( num, sizeof( num ), "%d", r.num );

			// 6 栏：号码 / 房间名 / 模式 / 地图 / 玩家 / 状态
			const char *cells[6] = { num, r.name, r.mode, r.map, r.players, "" };
			int aligns[6] = { QM_CENTER, QM_LEFT, QM_CENTER, QM_CENTER, QM_CENTER, QM_CENTER };

			for( int c = 0; c < 6; c++ )
			{
				// 整列文字统一右移一点；地图/玩家/状态再额外右移，压住表头小偏差
				int shift = (int)( 13 * uiStatic.scaleX ) + ( ( c >= 3 ) ? -(int)( 11 * uiStatic.scaleX ) : 0 );
				int x0 = m_scPos.x + (int)( w * fx[c] ) + shift;
				int x1 = m_scPos.x + (int)( w * fx[c + 1] ) + shift + ( ( c >= 3 ) ? -(int)( 11 * uiStatic.scaleX ) : 0 );
				int pad = ( c >= 1 ) ? (int)( 8 * uiStatic.scaleX ) : 0;

				unsigned int col = PackRGBA( 232, 222, 198, 255 );
				const char *txt = cells[c];

				if( c == 5 )
				{
					if( r.status == 1 )
					{
						txt = "In Game";
						// 满员的「游戏中」暗淡灰，没满的标红
						bool full = ( r.cap > 0 && r.cur >= r.cap );
						col = full ? PackRGBA( 120, 114, 104, 255 ) : PackRGBA( 245, 70, 60, 255 );
					}
					else { txt = "Waiting"; col = PackRGBA( 170, 210, 235, 255 ); }
				}

				int cy = y + (int)( 3 * uiStatic.scaleY );	// 整行六列一起下移

				UI_DrawString( font, Point( x0 + pad, cy ), Size( x1 - x0 - pad, fs ), txt,
					col, fs, aligns[c], ETF_SHADOW | ETF_NOSIZELIMIT );
			}
		}

		DrawScrollbar();
	}

	const char *Key( int key, int down ) override;

	CMenuArmory *m_pPage;
	Room m_rooms[32];
	int m_iCount = 0;
	int m_iOffset = 0;
	int m_iSel = 0;
	int m_iLock = -1;		// 已经加入的房间下标（-1 表示没有）
	bool m_bPicked = false;		// 用户是否真的点过某一行（没点就不显示房号）
	int m_iHover = -1;
	unsigned int m_iLastLive = 0;
	bool m_bHold = false;
	bool m_bSliding = false;
	int m_iPressY = 0;
	int m_iPressRow = -1;
	float m_flDrag = 0.0f;
	HIMAGE m_hEff;
	HIMAGE m_hThumb;
	float m_flLastClick;
	int m_iLastRow;
};


// ------------------------------------------------------------ section bar (武器/角色/道具/编辑)
class CSectionBar : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CSectionBar() : m_iActive( 0 )
	{
		for( int i = 0; i < 3; i++ )
			m_hPic[i] = 0;
		iFlags |= QMF_ACT_ONRELEASE;
		SetCharSize( QM_SMALLFONT );
	}

	void Draw() override;
	const char *Key( int key, int down ) override;
	int HitZone( int cx, int cy ) const;

	HIMAGE m_hPic[3];
	int m_iActive;
};

// WeaponTabIn 系列六页签实测边界（素材 510 宽：0 / 62 / 112 / 162 / 212 / 262 / 315）
// 只给前三个（武器/角色/道具）做可点，后三个标签保持装饰态
static const float g_flZoneL[3] = { 0.000f, 0.122f, 0.220f };
static const float g_flZoneR[3] = { 0.122f, 0.220f, 0.318f };

int CSectionBar::HitZone( int cx, int cy ) const
{
	if( cx < m_scPos.x || cx > m_scPos.x + m_scSize.w ) return -1;
	if( cy < m_scPos.y || cy > m_scPos.y + (int)( m_scSize.h * 0.55f ) ) return -1;

	float t = (float)( cx - m_scPos.x ) / (float)m_scSize.w;

	for( int i = 0; i < 3; i++ )
	{
		if( t >= g_flZoneL[i] && t <= g_flZoneR[i] )
			return i;
	}

	return -1;
}

const char *CSectionBar::Key( int key, int down )
{
	if( key != K_MOUSE1 )
		return 0;

	if( !down && ( iFlags & QMF_HASMOUSEFOCUS ) )
	{
		int z = HitZone( uiStatic.cursorX, uiStatic.cursorY );

		if( z >= 0 )
			ArmorySection( z );
	}

	return uiSoundNull;
}

void CSectionBar::Draw()
{
	// UI_FPointMall 里 4 张整条：HotNewTab(推荐) / WeaponTab(武器) / CharecterTab(角色) / ItemTab(道具)
	// 每张自带“当前页签高亮”，所以画对应那张即可，不用再叠色块
	static const char *art[3] =
	{
		ART_SECTION_W, ART_SECTION_CH, ART_SECTION_IT
	};

	int idx = ( m_iActive < 0 || m_iActive > 2 ) ? 0 : m_iActive;

	if( !m_hPic[idx] ) m_hPic[idx] = EngFuncs::PIC_Load( art[idx] );
	if( !m_hPic[idx] ) return;

	EngFuncs::PIC_Set( m_hPic[idx], 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( m_scPos, m_scSize );
}

// 道具页里「名片 / 喷漆」暂时没有可用道具：空网格 + 一行英文提示
class CPageHint : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CPageHint()
	{
		m_szText[0] = 0;
		iFlags = QMF_SILENT;
		SetCharSize( QM_SMALLFONT );
	}

	void SetText( const char *txt )
	{
		Q_strncpy( m_szText, txt ? txt : "", sizeof( m_szText ) );
	}

	void Draw() override
	{
		if( !m_szText[0] )
			return;

		UI_DrawString( font, m_scPos, m_scSize, m_szText,
			PackRGBA( 190, 185, 170, 255 ), (int)( 16 * uiStatic.scaleY ),
			QM_LEFT, ETF_SHADOW );
	}

private:
	char m_szText[64];
};

// ------------------------------------------------------------ page

static void GameRoomJoinRequest( void );
static void ArmorySetCharSide( int side );	// 房间切阵营时同步仓库角色阵营

// ------------------------------------------------------------ 第四界面：房间内（RoomBG + BagBG + 背包数字 + UI_Chat + UI_Channel）


class CGameRoomPanel : public CMenuBaseItem
{
public:
	typedef CMenuBaseItem BaseClass;

	CGameRoomPanel() : m_hBg( 0 ), m_hPanel( 0 ), m_hBagSide( 0 )
	{
		m_iPlayers = 6;
		m_iBot0 = 3;				// 左列（潜伏者）的 BOT 数
		m_iBot1 = 2;				// 右列（保卫者）的 BOT 数
		m_iChatType = 0;
		m_iBag = 1;
		memset( m_hWp, 0, sizeof( m_hWp ) );
		memset( m_szWp, 0, sizeof( m_szWp ) );
		memset( m_hSide, 0, sizeof( m_hSide ) );
		memset( m_szSide, 0, sizeof( m_szSide ) );
		m_iHoverBtn = -1;
		m_iPressBtn = -1;
		m_iSel = -1;
		m_iRoomNum = 0;
		m_iCap = 16;
		m_szRoom[0] = 0;
		m_szMap[0] = m_szMode[0] = 0;
		m_iJoinStart = 0;

		iFlags = QMF_MOUSEONLY | QMF_SILENT;
		SetCharSize( QM_SMALLFONT );
	}

	void SetInfo( const char *map, const char *mode )
	{
		Q_strncpy( m_szMap, map ? map : "", sizeof( m_szMap ) );
		Q_strncpy( m_szMode, mode ? mode : "", sizeof( m_szMode ) );
	}

	// 进入房间时把界面3那一行的整套信息带进来（房号/房间名/模式/地图/人数）
	// 加入别人的房间后，「加入游戏」位改成「准备 / 取消准备」开关
	bool m_bReady = false;
	// 阵营左右位置：false = 潜伏者左 / 保卫者右（烤图默认），true = 对调
	// 点上方「潜伏者」或「保卫者」两块阵营横幅任意一处即可切换
	bool m_bSwapTeam = false;
	// 名单行悬停高亮（ListEffectDown.tga），第一次用到时加载
	HIMAGE m_hListEff = 0;
	// 我在仓库里装备的名片（cl_namecard = NameCardN.tga）：铺在我这一行的名字底下
	HIMAGE m_hNameCard = 0;
	char m_szNameCard[64] = { 0 };
	HIMAGE m_hSlotCard = 0;			// MySlot.tga：永远铺在我这一行当边框
	HIMAGE m_hMapIcon = 0;			// 地图预览：mapicon/<bsp同名>.tga
	char m_szIconKey[32] = { 0 };	// 当前已加载的地图名（变了才重载）
	char m_szIconPath[128] = { 0 };
	unsigned int m_iJoinStart = 0;	// 点「准备」的时刻：等一会儿由房主（模拟）开局
	int m_iStatus = 0;		// 本房状态：0 等候中（要准备） / 1 游戏中（直接加入）

	void SetRoom( const char *name, int num, const char *map, const char *mode, int cur, int cap )
	{
		// 同一间房每帧都会重复同步人数，不能因此把「准备」状态刷掉
		bool sameRoom = ( m_iRoomNum == num ) && name && !strcmp( m_szRoom, name );

		Q_strncpy( m_szRoom, name ? name : "", sizeof( m_szRoom ) );
		m_iRoomNum = num;
		m_iCap = ( cap > 0 ) ? cap : 16;
		if( m_iCap > 16 ) m_iCap = 16;		// 名单区 8 行 x 左右两列 = 最多 16 人
		int cur2 = ( cur < 0 ) ? 0 : cur;
		if( cur2 > m_iCap ) cur2 = m_iCap;

		if( sameRoom )
		{
			// 同一间房每帧同步：人数只增不减，多出来的人先补到我对面那列
			if( cur2 > 1 + m_iBot0 + m_iBot1 )
			{
				int add = cur2 - ( 1 + m_iBot0 + m_iBot1 );
				int otherCol = m_bSwapTeam ? 1 : 0;

				while( add-- > 0 )
				{
					if( otherCol == 0 ? m_iBot0 < 8 : m_iBot1 < 8 )
					{
						if( otherCol == 0 ) m_iBot0++;
						else m_iBot1++;
					}
					else if( otherCol == 0 ? m_iBot1 < 7 : m_iBot0 < 7 )
					{
						if( otherCol == 0 ) m_iBot1++;
						else m_iBot0++;
					}
					else break;
				}
			}

			m_iPlayers = 1 + m_iBot0 + m_iBot1;
		}
		else
		{
			// 进新房间：我算 1 个人，其余全是 BOT，左右两列按人数平均分
			int total = cur2;

			if( total > 16 ) total = 16;
			if( total < 1 ) total = 1;

			int bots = total - 1;

			m_iBot0 = ( bots + 1 ) / 2;		// 左列（潜伏者）
			m_iBot1 = bots - m_iBot0;			// 右列（保卫者）

			if( m_iBot0 > 8 ) m_iBot0 = 8;
			if( m_iBot1 > 8 ) m_iBot1 = 8;

			m_iPlayers = 1 + m_iBot0 + m_iBot1;
		}
		SetInfo( map, mode );

		// 只有换了房间才回到「未准备」，并清掉上一间的开局计时
		if( !sameRoom )
		{
			m_bReady = false;
			m_iJoinStart = 0;

			// 新进一间房：先按仓库里角色当前阵营（cl_character 的 _bl / _gr）决定我在哪一列
			CharSelected();
			m_bSwapTeam = ( g_iCharSelSide == 1 );
			g_iRoomJoinTeam = m_bSwapTeam ? 1 : 2;
		}
	}

	// 设计坐标基于 1024x768
	int SX( int v ) const { return m_scPos.x + (int)( v * uiStatic.scaleX ); }
	int SY( int v ) const { return m_scPos.y + (int)( v * uiStatic.scaleY ); }
	int SW( int v ) const { return (int)( v * uiStatic.scaleX ); }
	int SH( int v ) const { return (int)( v * uiStatic.scaleY ); }

	// 名单区严格贴 RoomBG 烤图的网格（800x600 实测）：
	//   列表左内边 269、竖分割 527、右内边 786；顶部 173、行高 30、底 413
	//   换算到 1024x768 设计坐标：344 / 674 / 1006；221 / 38.4 / 528
	int LX() const { return SX( 344 ); }
	int LY() const { return SY( 221 ); }
	int LW() const { return SW( 662 ); }	// 344..1006
	int LH() const { return SH( 307 ); }	// 221..528
	int RowH() const { int rh = LH() / 8; return rh > 0 ? rh : 1; }

	struct BtnDef { const char *up; const char *down; const char *focus; int x, y, w, h; bool art; };

	void GetBtn( int i, BtnDef &b ) const
	{
		static const char *up[4] = { "gfx/shell/armory/CfRoom/TeamChangeUp.tga",
			"gfx/shell/armory/CfRoom/CleaveUp.tga", "gfx/shell/armory/CfRoom/InviteUp.tga",
			"gfx/shell/armory/CfRoom/JoinUp.tga" };
		static const char *dn[4] = { "gfx/shell/armory/CfRoom/TeamChangeDown.tga",
			"gfx/shell/armory/CfRoom/CleaveDown.tga", "gfx/shell/armory/CfRoom/InviteDown.tga",
			"gfx/shell/armory/CfRoom/JoinDown.tga" };
		static const char *fc[4] = { "gfx/shell/armory/CfRoom/TeamChangeFocus.tga",
			"gfx/shell/armory/CfRoom/CleaveFocus.tga", "gfx/shell/armory/CfRoom/InviteFocus.tga",
			"gfx/shell/armory/CfRoom/JoinFocus.tga" };
		// 0=更换队伍；1/2/3 = 踢人/邀请/加入游戏，直接压住 RoomBG 烤图里的灰色底板
		// 实测 RoomBG.png(800x600) 底板外框：踢人 578..639 / 邀请 645..705 / 加入 710..789，y 423..455
		// 换算到 1024 画布（x/y 各乘 1.28）：踢人 740|541|79|42，邀请 826|541|78|42，加入 909|541|102|42
		static const int gx[4] = { 646, 738, 826, 909 };
		static const int gw[4] = { 84, 86, 78, 106 };
		// 高度 50，整体下移 4px
		static const int gh[4] = { 50, 50, 50, 50 };
		static const int gy[4] = { 539, 539, 539, 539 };

		b.up = up[i]; b.down = dn[i]; b.focus = fc[i];
		b.x = gx[i]; b.y = gy[i]; b.w = gw[i]; b.h = gh[i];
		b.art = true;
	}

	bool HitBtn( int cx, int cy, int &idx ) const
	{
		for( int i = 0; i < 4; i++ )
		{
			BtnDef b; GetBtn( i, b );
			if( cx >= SX( b.x ) && cx <= SX( b.x + b.w ) && cy >= SY( b.y ) && cy <= SY( b.y + b.h ) )
			{
				idx = i;
				return true;
			}
		}
		return false;
	}

	// 两块阵营横幅（左 = 潜伏者 340..681 / 右 = 保卫者 665..1010，y 129..230）
	// 命中返回 0 = 点了潜伏者，1 = 点了保卫者，-1 = 都没点
	int HitTeamBanner( int cx, int cy ) const
	{
		static const int rc[2][4] = { { 340, 129, 341, 101 }, { 665, 129, 345, 101 } };

		for( int i = 0; i < 2; i++ )
		{
			if( cx >= SX( rc[i][0] ) && cx <= SX( rc[i][0] + rc[i][2] ) &&
				cy >= SY( rc[i][1] ) && cy <= SY( rc[i][1] + rc[i][3] ) )
				return i;
		}
		return -1;
	}

	void Draw()
	{
		// 加入别人的房间：按「准备」后，模拟房主在约 1.2 秒后开局
		// （本地没有真服务器，否则会一直卡在房间里）
		// 等候中的房间：按了准备、过 1.2 秒由房主（模拟）开局
		if( !g_bRoomHost && m_iStatus == 0 && m_bReady && m_iJoinStart &&
			( uiStatic.realTime - m_iJoinStart ) >= 1200 )
		{
			m_iJoinStart = 0;
			StartGameFromRoom( m_szMap, ( m_iPlayers > 1 ) ? ( m_iPlayers - 1 ) : 0 );
		}

		// 优先读 CfRoom 内的新版资源（外置 armory 目录若残留旧图，不会顶掉这一套）
		if( !m_hBg )
		{
			m_hBg = EngFuncs::PIC_Load( "gfx/shell/armory/CfRoom/RoomBG.tga" );
			if( !m_hBg ) m_hBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Room/RoomBG.tga" );
		}
		if( !m_hPanel ) m_hPanel = EngFuncs::PIC_Load( "gfx/shell/armory/BagBG.tga" );

		int w = m_scSize.w, h = m_scSize.h;

		if( m_hBg )
		{
			EngFuncs::PIC_Set( m_hBg, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( m_scPos, Size( w, h ) );
		}

		// 房间信息面板上方的地图预览窗（RoomBG 800x600 的 25..238 / 137..219，×1.28 到 1024 画布）
		if( strcmp( m_szIconKey, m_szMap ) != 0 )
		{
			Q_strncpy( m_szIconKey, m_szMap, sizeof( m_szIconKey ) );
			m_szIconPath[0] = 0;
			m_hMapIcon = CF_LoadMapIcon( m_szMap, m_szIconPath, sizeof( m_szIconPath ) );
		}

		if( m_hMapIcon )
		{
			EngFuncs::PIC_Set( m_hMapIcon, 255, 255, 255, 255 );
			// RoomBG 内窗 800x600 实测 30..237 / 139..220，×1.28 = 38..303 / 178..282
			EngFuncs::PIC_DrawTrans( Point( SX( 38 ), SY( 178 ) ), Size( SW( 265 ), SH( 104 ) ) );
		}

		// 生化模式沿用烤图原样（不显示潜伏者/VS/保卫者头图），其他模式用 CF 头图盖掉烤图里的“玩家列表”横幅
		{
			// 先画右半，再画左半：左半右缘的淡出盖在蓝色上，中线不留黑缝
			static const char *vsArt[3] = { "gfx/shell/armory/UI_Channel/GRFocus.tga",
				"gfx/shell/armory/UI_Channel/BLFocus.tga", "gfx/shell/armory/UI_Channel/VS.tga" };
			static const char *vsAlt[3] = { "gfx/shell/armory/CfRoom/GRFocus.tga",
				"gfx/shell/armory/CfRoom/BLFocus.tga", "gfx/shell/armory/CfRoom/VS.tga" };
			// 左/右两个横幅槽（VS 徽标在中间）。两张阵营 TGA 位置固定：
			// 左 = 潜伏者(BL)，右 = 保卫者(GR)，点横幅只改「我属于哪一队」，不换图位置
			static int slotRect[2][4] = { { 340, 129, 341, 101 }, { 665, 129, 345, 101 } };
			static int vsRect[4] = { 627, 138, 92, 78 };

			int teamOfSlot[2] = { 1, 0 };

			const char *modeCode = ModeCodeOf( m_szMode );
			bool isZombie = ( modeCode[0] == 'z' && modeCode[1] == 'b' )
				|| !strncmp( m_szMode, "zb", 2 ) || strstr( m_szMode, "Zombie" ) != NULL;

			if( !isZombie )
			{
			// 先画右半、再画左半，避免中线出现黑缝（与原来一致）
			for( int k = 1; k >= 0; k-- )
			{
				const int i = teamOfSlot[k];
				HIMAGE h = EngFuncs::PIC_Load( vsArt[i] );
				if( !h ) h = EngFuncs::PIC_Load( vsAlt[i] );
				if( !h ) h = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Room/BLFocus.tga" );
				if( !h ) continue;
				EngFuncs::PIC_Set( h, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( SX( slotRect[k][0] ), SY( slotRect[k][1] ) ),
					Size( SW( slotRect[k][2] ), SH( slotRect[k][3] ) ) );
			}

			// 中间 VS
			{
				HIMAGE h = EngFuncs::PIC_Load( vsArt[2] );
				if( !h ) h = EngFuncs::PIC_Load( vsAlt[2] );
				if( h )
				{
					EngFuncs::PIC_Set( h, 255, 255, 255, 255 );
					EngFuncs::PIC_DrawTrans( Point( SX( vsRect[0] ), SY( vsRect[1] ) ),
						Size( SW( vsRect[2] ), SH( vsRect[3] ) ) );
				}
			}
			}
		}

		// 左下“背包”面板（BagBG 底图）
		if( m_hPanel )
		{
			EngFuncs::PIC_Set( m_hPanel, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( SX( 13 ), SY( 440 ) ), Size( SW( 332 ), SH( 317 ) ) );
		}

		// 背包槽号 1..7：用仓库页同一套背包数字按钮（bag1up..bag7up，选中态用 BagFocus）
		for( int i = 0; i < 7; i++ )
		{
			char numPath[64];

			if( i + 1 == m_iBag )
				snprintf( numPath, sizeof( numPath ), "gfx/shell/armory/Bag%dDown.tga", i + 1 );
			else if( i == 0 )
				strcpy( numPath, "gfx/shell/armory/bag1up.tga" );
			else
				snprintf( numPath, sizeof( numPath ), "gfx/shell/armory/Bag%dup.tga", i + 1 );

			HIMAGE hNum = EngFuncs::PIC_Load( numPath );

			if( hNum )
			{
				EngFuncs::PIC_Set( hNum, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( SX( 56 + i * 34 ), SY( 485 ) ), Size( SW( 31 ), SH( 22 ) ) );
			}
		}

		// 背包内的主武器 / 副武器 TGA：直接读仓库装备（cl_bpN_primary / secondary），
		// 换背包或换枪后自动更新。矩形对齐 BagBG 两个照片窗（1024x768 设计坐标）
		{
			static const int wpSlot[2] = { 0, 1 };
			static const int wpRect[2][4] = { { 36, 532, 143, 68 }, { 36, 638, 142, 70 } };
			static const float wpIconScale = 1.5f;

			for( int i = 0; i < 2; i++ )
			{
				char icon[64];
				int bp = ( m_iBag >= 1 && m_iBag <= 7 ) ? m_iBag : 1;

				BuildIcon( icon, sizeof( icon ), wpSlot[i], SlotValueBag( bp, wpSlot[i] ) );

				if( stricmp( m_szWp[i], icon ) )
				{
					Q_strncpy( m_szWp[i], icon, sizeof( m_szWp[i] ) );
					m_hWp[i] = icon[0] ? EngFuncs::PIC_Load( icon ) : 0;
				}

				if( !m_hWp[i] ) continue;

				Size picSize = EngFuncs::PIC_Size( m_hWp[i] );
				Size box( SW( wpRect[i][2] ), SH( wpRect[i][3] ) );

				if( picSize.w <= 0 || picSize.h <= 0 ) continue;

				float sc = (float)box.w / (float)picSize.w;

				if( picSize.h * sc > box.h )
					sc = (float)box.h / (float)picSize.h;

				// 武器 TGA 透明留边很大，按窗口等比装进去后枪身只有一半大，
				// 再整体放大到 CF 的比例（枪身约占照片窗 3/4）
				Size drawSize( (int)( picSize.w * sc * wpIconScale ), (int)( picSize.h * sc * wpIconScale ) );

				EngFuncs::PIC_Set( m_hWp[i], 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( SX( wpRect[i][0] ) + ( box.w - drawSize.w ) / 2,
					SY( wpRect[i][1] ) + ( box.h - drawSize.h ) / 2 ), drawSize );
			}
		}

		int fs = (int)( 13 * uiStatic.scaleY );
		int rh = RowH();

		// BOT 行也铺名片条：从 armory/NameCard/ 那套 256x29 铭牌里按格子序号随机取一张
		// （namecard165.tga 整张全黑，已剔除）
		static const char *const s_botCards[] =
		{
			"NameCard1.tga", "NameCard2.tga", "NameCard3.tga", "NameCard4.tga", "NameCard5.tga", "NameCard6.tga",
			"NameCard7.tga", "NameCard8.tga", "NameCard9.tga", "NameCard10.tga", "NameCard11.tga", "NameCard12.tga",
			"NameCard13.tga", "NameCard14.tga", "NameCard15.tga", "NameCard16.tga", "NameCard17.tga",
			"NameCard18.tga", "NameCard19.tga", "NameCard20.tga", "NameCard21.tga", "NameCard22.tga",
			"NameCard23.tga", "NameCard24.tga", "NameCard25.tga", "NameCard26.tga", "NameCard27.tga",
			"NameCard28.tga", "NameCard29.tga", "NameCard30.tga", "NameCard31.tga", "NameCard32.tga",
			"NameCard33.tga", "NameCard34.tga", "NameCard35.tga", "NameCard36.tga", "NameCard37.tga",
			"NameCard38.tga", "NameCard39.tga", "NameCard40.tga", "NameCard41.tga", "NameCard42.tga",
			"NameCard43.tga", "NameCard44.tga", "NameCard45.tga", "NameCard46.tga", "NameCard47.tga",
			"NameCard48.tga", "NameCard49.tga", "NameCard50.tga", "NameCard51.tga", "NameCard52.tga",
			"NameCard53.tga", "NameCard54.tga", "NameCard55.tga", "NameCard56.tga", "NameCard57.tga",
			"NameCard58.tga", "NameCard59.tga", "NameCard60.tga", "NameCard61.tga", "NameCard62.tga",
			"NameCard63.tga", "NameCard64.tga", "NameCard65.tga", "NameCard66.tga", "NameCard67.tga",
			"NameCard68.tga", "NameCard69.tga", "NameCard70.tga", "NameCard71.tga", "NameCard72.tga",
			"NameCard73.tga", "NameCard74.tga", "NameCard75.tga", "NameCard76.tga", "NameCard77.tga",
			"NameCard78.tga", "NameCard79.tga", "NameCard80.tga", "NameCard81.tga", "NameCard82.tga",
			"NameCard83.tga", "NameCard84.tga", "NameCard85.tga", "NameCard86.tga", "NameCard87.tga",
			"NameCard88.tga", "NameCard89.tga", "NameCard90.tga", "NameCard91.tga", "NameCard92.tga",
			"NameCard93.tga", "NameCard94.tga", "NameCard95.tga", "NameCard96.tga", "NameCard97.tga",
			"NameCard98.tga", "NameCard99.tga", "NameCard100.tga", "NameCard101.tga", "NameCard102.tga",
			"namecard103.tga", "NameCard104.tga", "NameCard105.tga", "Namecard106.tga", "Namecard107.tga",
			"Namecard108.tga", "Namecard109.tga", "Namecard110.tga", "Namecard111.tga", "Namecard112.tga",
			"Namecard113.tga", "NameCard114.tga", "NameCard115.tga", "Namecard116.tga", "NameCard117.tga",
			"NameCard118.tga", "NameCard119.tga", "NameCard120.tga", "NameCard121.tga", "NameCard122.tga",
			"NameCard123.tga", "NameCard124.tga", "namecard125.tga", "NameCard126.tga", "NameCard127.tga",
			"NameCard128.tga", "NameCard129.tga", "NameCard130.tga", "NameCard131.tga", "NameCard132.tga",
			"NameCard133.tga", "NameCard134.tga", "NameCard135.tga", "NameCard136.tga", "NameCard137.tga",
			"namecard138.tga", "namecard139.tga", "namecard140.tga", "namecard141.tga", "namecard142.tga",
			"namecard143.tga", "namecard144.tga", "namecard145.tga", "namecard146.tga", "namecard147.tga",
			"namecard148.tga", "namecard149.tga", "namecard150.tga", "namecard151.tga", "namecard152.tga",
			"namecard153.tga", "namecard154.tga", "namecard155.tga", "namecard156.tga", "namecard157.tga",
			"namecard158.tga", "namecard159.tga", "namecard160.tga", "namecard161.tga", "namecard162.tga",
			"namecard163.tga", "namecard164.tga",
		};

		// 每格缓存随机结果：同一地图 + 同一格子不重掷，避免每帧乱跳
		static char s_botCardPath[16][64];
		static HIMAGE s_botCardH[16] = { 0 };
		int nBotCards = (int)( sizeof( s_botCards ) / sizeof( s_botCards[0] ) );

		uint mapSeed = 0;
		for( const char *mp = m_szMap; mp && *mp; mp++ )
			mapSeed = mapSeed * 131u + (uint)(unsigned char)*mp;

		// 名字坐标可以在控制台直接调：cf_room_name_x / cf_room_name_y
		// （x 是列内左边距，y 是在行高内额外下移的像素，1024x768 设计坐标）
		static bool s_bCvarInit = false;
		if( !s_bCvarInit )
		{
			EngFuncs::CvarRegister( "cf_room_name_x", "10", FCVAR_ARCHIVE );
			EngFuncs::CvarRegister( "cf_room_name_y", "0", FCVAR_ARCHIVE );
			s_bCvarInit = true;
		}

		const int nameX = (int)EngFuncs::GetCvarFloat( "cf_room_name_x" );
		const int nameY = (int)EngFuncs::GetCvarFloat( "cf_room_name_y" );

		if( !m_hListEff )
			m_hListEff = EngFuncs::PIC_Load( "gfx/shell/armory/ListEffectDown.tga" );

		// 选手名单双排：左列 / 右列各一队，和上方 潜伏者 / 保卫者 横幅一一对应。
		// 烤图 RoomBG.tga 的名单区就是 8 行分隔线，一列 8 行 = 每边 8 人，全房 16 人。
		int half = 8;

		// 左右列的格子矩形（贴着烤图的竖分割线，不再简单对半分）
		static const int colRect[2][2] = { { 344, 330 }, { 674, 332 } };

		// 左右列各自的归属固定：左列=潜伏者、右列=保卫者。
		// BOT 各自钉在自己那一列不动，切阵营只让我自己这一行跳到对面那列。
		int myCol = m_bSwapTeam ? 0 : 1;

		for( int k = 0; k < 2; k++ )
		{
			int colX = SX( colRect[k][0] );
			int colW = SW( colRect[k][1] );

			// 本列的 BOT 占最上面几行，我在这一列时就排在这些 BOT 下面一行
			int bots = ( k == 0 ) ? m_iBot0 : m_iBot1;
			int myRow = -1;

			if( k == myCol )
			{
				myRow = bots;

				if( myRow > 7 ) myRow = 7;		// 极端满员时压到最后一格
			}

			int cnt = bots;

			if( cnt > 8 ) cnt = 8;

			for( int r = 0; r < half; r++ )
			{
				bool isMe = ( r == myRow );
				bool isBot = ( !isMe && r < cnt );
				int y = LY() + r * rh;

				// 行悬停：铺 ListEffectDown.tga —— 只铺这一格（列宽 x 行高），
				// 与烤图网格的分隔线严格重合，不再跨到另一列
				bool hot = ( uiStatic.cursorX >= colX && uiStatic.cursorX <= colX + colW &&
					uiStatic.cursorY >= y && uiStatic.cursorY <= y + rh );

				// 名字：我自己那行取账号昵称（Player name），其余选手显示 BotProfile.db 里的真实 bot 名。
				// 只有当我在对面那列时，本列第 myRow 格才是我，否则纯 BOT
				bool inThisCol = isMe || ( k == myCol && r < cnt && r != myRow ) || isBot;

				if( inThisCol )
				{
					char name[64];

					if( isMe )
					{
						const char *me = EngFuncs::GetCvarString( "name" );

						if( !me || !me[0] ) me = "Player";
						Q_strncpy( name, me, sizeof( name ) );
					}
					else
					{
						// 真实 bot 名字：同一房间 16 个格子按地图种子错开取，互不重复
						int base = (int)( mapSeed % (uint)s_nBotNames );
						int idx = ( base + k * 8 + r ) % s_nBotNames;
						Q_strncpy( name, s_botNames[idx], sizeof( name ) );
					}

					Point namePos( colX + SW( nameX ), y + ( rh - fs ) / 2 + SH( nameY ) );
					Size  nameSize( SW( 190 ), fs );
					uint  justify = QM_LEFT;

					// 1) 边框常驻：我和 BOT 每一行都铺 MySlot.tga 当外框
					if( !m_hSlotCard )
						m_hSlotCard = EngFuncs::PIC_Load( "gfx/shell/armory/MySlot.tga" );

					int insetX = (int)( colW * 2.0f / 258.0f );	// MySlot 原图边框 2px
					int insetY = (int)( rh * 2.0f / 29.0f );

					if( m_hSlotCard )
					{
						EngFuncs::PIC_Set( m_hSlotCard, 255, 255, 255, 255 );
						EngFuncs::PIC_DrawTrans( Point( colX, y ), Size( colW, rh ) );
					}

					// 2) 名片嵌在边框内窗里
					HIMAGE cardH = 0;

					if( isMe )
					{
						// 我这一行：仓库里装备的名片（cl_namecard）
						const char *card = EngFuncs::GetCvarString( "cl_namecard" );

						if( card && card[0] )
						{
							char path[96];
							snprintf( path, sizeof( path ), "gfx/shell/armory/NameCard/%s", card );

							if( strcmp( m_szNameCard, path ) != 0 )
							{
								Q_strncpy( m_szNameCard, path, sizeof( m_szNameCard ) );
								m_hNameCard = 0;
							}

							if( !m_hNameCard )
								m_hNameCard = EngFuncs::PIC_Load( path );

							cardH = m_hNameCard;
						}
						else
						{
							m_szNameCard[0] = 0;
							m_hNameCard = 0;
						}
					}
					else
					{
						// BOT 行：随机一张 NameCard
						int slot = k * 8 + r;
						int idx = (int)( ( ( mapSeed ^ ( (uint)slot * 2654435761u ) ) >> 6 ) % (uint)nBotCards );

						char path[64];
						snprintf( path, sizeof( path ), "gfx/shell/armory/NameCard/%s", s_botCards[idx] );

						if( strcmp( s_botCardPath[slot], path ) != 0 )
						{
							Q_strncpy( s_botCardPath[slot], path, sizeof( s_botCardPath[slot] ) );
							s_botCardH[slot] = 0;
						}

						if( !s_botCardH[slot] )
							s_botCardH[slot] = EngFuncs::PIC_Load( path );

						cardH = s_botCardH[slot];
					}

					if( cardH )
					{
						EngFuncs::PIC_Set( cardH, 255, 255, 255, 255 );
						EngFuncs::PIC_DrawTrans( Point( colX + insetX, y + insetY ),
							Size( colW - insetX * 2, rh - insetY * 2 ) );
					}

					// 3) 名字压在名片条上左对齐：我和 BOT 都用固定左边距 55
					int nameDX = SW( 55 );

					namePos = Point( colX + nameDX, y + ( rh - fs ) / 2 + SH( nameY ) );
					nameSize = Size( colW - nameDX - SW( 20 ), fs );
					justify = QM_LEFT;

					UI_DrawString( font, namePos, nameSize, name,
						PackRGBA( 232, 222, 198, 255 ), fs, justify,
						ETF_SHADOW | ETF_NOSIZELIMIT );
				}

				// 悬停高亮放最上层：名片条 / 名字都画完之后再铺，
				// 否则我这一行的名片会把 ListEffectDown.tga 完全盖住，看不到悬停
				if( hot && m_hListEff )
				{
					EngFuncs::PIC_Set( m_hListEff, 255, 255, 255, 255 );
					EngFuncs::PIC_DrawTrans( Point( colX, y ), Size( colW, rh ) );
				}
			}
		}

		// 左侧烤图标签旁补动态值：比赛类型 / 地图名
		UI_DrawString( font, Point( SX( 126 ), SY( 291 ) ), Size( SW( 176 ), fs ), m_szMode,
			PackRGBA( 232, 222, 198, 255 ), fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

		UI_DrawString( font, Point( SX( 126 ), SY( 314 ) ), Size( SW( 176 ), fs ), m_szMap,
			PackRGBA( 232, 222, 198, 255 ), fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

		// 更换队伍（RoomBG 没有这枚烤图，自绘）；踢人/邀请/加入游戏 保留烤图，只做热区
		for( int i = 0; i < 4; i++ )
		{
			BtnDef b; GetBtn( i, b );
			if( !b.art ) continue;

			bool hot = ( m_iPressBtn != i ) && ( uiStatic.cursorX >= SX( b.x ) && uiStatic.cursorX <= SX( b.x + b.w ) &&
				uiStatic.cursorY >= SY( b.y ) && uiStatic.cursorY <= SY( b.y + b.h ) );

			const char *path = ( m_iPressBtn == i ) ? b.down : ( hot ? b.focus : b.up );

			// 加入别人房间后第 4 个按钮换成准备/取消准备（同尺寸同位置）
			if( i == 3 && g_bRoomHost )
			{
				// 房主：开始游戏（无人时禁用态）
				if( m_iPlayers <= 1 )
					path = "gfx/shell/armory/StartDisable.tga";
				else
					path = ( m_iPressBtn == i ) ? "gfx/shell/armory/StartDown.tga" :
						( hot ? "gfx/shell/armory/StartFocus.tga" : "gfx/shell/armory/StartUp.tga" );
			}
			else if( i == 3 && m_iStatus == 1 )
			{
				// 房间已经在游戏中：直接「加入游戏」，不再等房主开局
				path = ( m_iPressBtn == i ) ? "gfx/shell/armory/JoinDown.tga" :
					( hot ? "gfx/shell/armory/JoinFocus.tga" : "gfx/shell/armory/JoinUp.tga" );
			}
			else if( i == 3 )
			{
				// 房间还在等候中：走 准备 / 取消准备
				const char *rdUp = m_bReady ? "gfx/shell/armory/ReadyCancelUp.tga" : "gfx/shell/armory/ReadyUp.tga";
				const char *rdFc = m_bReady ? "gfx/shell/armory/ReadyCancelfocus.tga" : "gfx/shell/armory/ReadyFocus.tga";
				const char *rdDn = m_bReady ? "gfx/shell/armory/ReadyCanceldown.tga" : "gfx/shell/armory/ReadyDown.tga";
				path = ( m_iPressBtn == i ) ? rdDn : ( hot ? rdFc : rdUp );
			}
			HIMAGE hp = EngFuncs::PIC_Load( path );

			// 兼容旧资源位置：CfRoom 缺失时退回 UI_Channel / 根目录副本
			if( !hp )
			{
				static const char *oldUp[4] = { "gfx/shell/armory/UI_Channel/TeamChangeUp.tga",
					"gfx/shell/armory/UI_Channel/CleaveUp.tga", "gfx/shell/armory/UI_Channel/InviteUp.tga",
					"gfx/shell/armory/JoinUp.tga" };
				static const char *oldDn[4] = { "gfx/shell/armory/UI_Channel/TeamChangeDown.tga",
					"gfx/shell/armory/UI_Channel/CleaveDown.tga", "gfx/shell/armory/UI_Channel/InviteDown.tga",
					"gfx/shell/armory/JoinDown.tga" };
				static const char *oldFc[4] = { "gfx/shell/armory/UI_Channel/TeamChangeFocus.tga",
					"gfx/shell/armory/UI_Channel/CleaveFocus.tga", "gfx/shell/armory/UI_Channel/InviteFocus.tga",
					"gfx/shell/armory/JoinFocus.tga" };
				int k = ( m_iPressBtn == i ) ? 0 : ( hot ? 2 : 1 );
				const char *fb = ( k == 0 ) ? oldDn[i] : ( k == 2 ? oldFc[i] : oldUp[i] );
				hp = EngFuncs::PIC_Load( fb );
			}

			if( hp )
			{
				EngFuncs::PIC_Set( hp, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( SX( b.x ), SY( b.y ) ), Size( SW( b.w ), SH( b.h ) ) );
			}
		}

		// 光标悬停在左下武器框（BagBG 面板）上时，紧贴 BagBG 右侧再画一张 BagBG1
		if( uiStatic.cursorX >= SX( 13 ) && uiStatic.cursorX <= SX( 13 + 332 ) &&
			uiStatic.cursorY >= SY( 440 ) && uiStatic.cursorY <= SY( 440 + 317 ) )
		{
			if( !m_hBagSide ) m_hBagSide = EngFuncs::PIC_Load( "gfx/shell/armory/BagBG1.tga" );

			if( m_hBagSide )
			{
				// BagBG1 原图 239x168，按 BagBG 同一比例（332/260 ≈ 1.28）铺
				EngFuncs::PIC_Set( m_hBagSide, 255, 255, 255, 255 );
				// 顶边对齐 BagBG 第一个武器框上缘（背包数字条下方，约 520）
				EngFuncs::PIC_DrawTrans( Point( SX( 13 + 332 ), SY( 520 ) ),
					Size( SW( 239 * 332 / 260 ), SH( 168 * 317 / 248 ) ) );

				// BagBG1 的窗：上面一个大窗 = 近战武器，下面三个小窗 = 三个投掷物
				static const int sideSlot[4] = { 2, 3, 4, 5 };
				// 实测 BagBG1(239x168) 的窗：大窗 x8..122 / y11..70，
				// 三个小窗 y92..127，x 8..72 / 84..148 / 160..224，按 1.28 倍换算
				static const int sideRect[4][4] = { { 355, 534, 147, 77 },
					{ 355, 638, 83, 46 }, { 452, 638, 83, 46 }, { 549, 638, 83, 46 } };
				static const float sideScale[4] = { 1.5f, 1.0f, 1.0f, 1.0f };

				int bp = ( m_iBag >= 1 && m_iBag <= 7 ) ? m_iBag : 1;

				for( int i = 0; i < 4; i++ )
				{
					char icon[64];

					BuildIcon( icon, sizeof( icon ), sideSlot[i], SlotValueBag( bp, sideSlot[i] ) );

					if( stricmp( m_szSide[i], icon ) )
					{
						Q_strncpy( m_szSide[i], icon, sizeof( m_szSide[i] ) );
						m_hSide[i] = icon[0] ? EngFuncs::PIC_Load( icon ) : 0;
					}

					if( !m_hSide[i] ) continue;

					Size picSize = EngFuncs::PIC_Size( m_hSide[i] );
					Size box( SW( sideRect[i][2] ), SH( sideRect[i][3] ) );

					if( picSize.w <= 0 || picSize.h <= 0 ) continue;

					// 与仓库装备槽同一显示尺寸：
					// 近战武器按 EQ_W*0.55 x EQ_H 的相框装，
					// 三个投掷物按仓库雷位规则（60x31 槽再放大 2.5 倍）
					float innerW, innerH;

					if( i == 0 )
					{
						innerW = EQ_W * 0.55f * uiStatic.scaleX;
						innerH = EQ_H * uiStatic.scaleY;
					}
					else
					{
						innerW = GS_W * 2.5f * uiStatic.scaleX;
						innerH = GS_H * 2.5f * uiStatic.scaleY;
					}

					float sc = innerW / (float)picSize.w;

					if( picSize.h * sc > innerH )
						sc = innerH / (float)picSize.h;

					Size drawSize( (int)( picSize.w * sc ), (int)( picSize.h * sc ) );

					EngFuncs::PIC_Set( m_hSide[i], 255, 255, 255 );
					EngFuncs::PIC_DrawTrans( Point( SX( sideRect[i][0] ) + ( box.w - drawSize.w ) / 2,
						SY( sideRect[i][1] ) + ( box.h - drawSize.h ) / 2 ), drawSize );
				}
			}
		}

		// 聊天类型按钮（UI_Chat）：普通 / 全部 / 团队 三态
		const char *chatArt = ( m_iChatType == 0 ) ? "gfx/shell/armory/UI_Chat/chattypeUp.tga" :
			( ( m_iChatType == 1 ) ? "gfx/shell/armory/UI_Chat/chattypefocus.tga" : "gfx/shell/armory/UI_Chat/chattypedown.tga" );

		HIMAGE hChat = EngFuncs::PIC_Load( chatArt );

		if( hChat )
		{
			EngFuncs::PIC_Set( hChat, 255, 255, 255, 255 );
			// UI_Chat.ini: chattype 413|721|32|32
			EngFuncs::PIC_DrawTrans( Point( SX( 413 ), SY( 721 ) ), Size( SW( 32 ), SH( 32 ) ) );
		}

		HIMAGE hOpt = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Chat/ChatOption_UP.tga" );

		if( hOpt )
		{
			EngFuncs::PIC_Set( hOpt, 255, 255, 255, 255 );
			// UI_Chat.ini: ChatOption 446|721|32|32
			EngFuncs::PIC_DrawTrans( Point( SX( 446 ), SY( 721 ) ), Size( SW( 32 ), SH( 32 ) ) );
		}

		const char *chatLabel = ( m_iChatType == 0 ) ? "NORMAL" : ( ( m_iChatType == 1 ) ? "ALL" : "TEAM" );

		// UI_Chat.ini: Label 349|721|64|32（右对齐贴住 chattype 图标）
		UI_DrawString( font, Point( SX( 349 ), SY( 728 ) ), Size( SW( 64 ), SH( 24 ) ), chatLabel,
			PackRGBA( 210, 225, 235, 255 ), fs, QM_RIGHT, ETF_SHADOW | ETF_NOSIZELIMIT );

		// UI_Chat.ini: EditBox 491|723|512|32
		UI_DrawString( font, Point( SX( 491 ), SY( 728 ) ), Size( SW( 500 ), SH( 24 ) ), "PRESS TO CHAT",
			PackRGBA( 140, 148, 156, 255 ), fs, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );
	}

	const char *Key( int key, int down ) override
	{
		if( key != K_MOUSE1 ) return 0;

		if( down )
		{
			// 点上方横幅 = 选阵营：点潜伏者（左）我就在左列，点保卫者（右）我就在右列。
			// 两张阵营 TGA 自己不动。
			int banner = HitTeamBanner( uiStatic.cursorX, uiStatic.cursorY );

			// 点名单里任意一格也算选阵营：点左列（潜伏者）就站左列，点右列（保卫者）就站右列
			if( banner < 0 && uiStatic.cursorY >= LY() && uiStatic.cursorY <= LY() + RowH() * 8 )
			{
				// 与 Draw() 里同一组格子矩形（1024x768 设计坐标）
				static const int hitCol[2][2] = { { 344, 330 }, { 674, 332 } };

				for( int k = 0; k < 2; k++ )
				{
					if( uiStatic.cursorX >= SX( hitCol[k][0] ) &&
						uiStatic.cursorX <= SX( hitCol[k][0] + hitCol[k][1] ) )
					{
						banner = k;
						break;
					}
				}
			}

			if( banner >= 0 )
			{
				m_bSwapTeam = ( banner == 0 );	// true = 我是潜伏者
				g_iRoomJoinTeam = m_bSwapTeam ? 1 : 2;	// 开局要落到的真实队伍

				// 仓库里的角色也跟着换到这一边：cl_character 改成 <id>_bl / <id>_gr，
				// 装备中的角色卡阵营位同步，仓库页立刻刷新成对应立绘
				ArmorySetCharSide( m_bSwapTeam ? 1 : 0 );

				m_iPressBtn = -1;
				return uiSoundNull;
			}

			int idx = -1;
			m_iPressBtn = HitBtn( uiStatic.cursorX, uiStatic.cursorY, idx ) ? idx : -1;
			return uiSoundNull;
		}

		int idx = -1;
		bool hit = HitBtn( uiStatic.cursorX, uiStatic.cursorY, idx );

		if( hit && idx == m_iPressBtn )
		{
			if( idx == 3 )
			{
				if( g_bRoomHost )
				{
					// 房主点开始：先把面板上的人数落到 bot_quota，再按本房地图开本地服务器
					if( m_iPlayers > 1 )
					{
						g_iCrBots = m_iPlayers - 1;
						if( g_iCrBots > 32 ) g_iCrBots = 32;

						// 开图前先退出仓库菜单：留着一个开着的新界面，
						// 之后从旧界面再开一局时会在 vid_restart 里踩到失效的图片句柄
						ArmoryBeginStartGame( m_szMap, -1 );
					}
				}
				else if( m_iStatus == 1 )
				{
					// 房间里已经在打：点一下「加入游戏」直接进局，BOT 数 = 房里人数 - 1
					m_bReady = true;
					m_iJoinStart = 0;

					ArmoryBeginStartGame( m_szMap, ( m_iPlayers > 1 ) ? ( m_iPlayers - 1 ) : 0 );
				}
				else
				{
					// 房间还在等候中：准备 / 取消准备，等房主（模拟）开局
					m_bReady = !m_bReady;
					m_iJoinStart = m_bReady ? uiStatic.realTime : 0;
				}
			}
			else if( idx == 1 )	// 踢人：房里少一个 BOT（先踢对面阵营的）
			{
				if( g_bRoomHost && m_iPlayers > 1 )
				{
					m_iPlayers--;

					int otherCol = m_bSwapTeam ? 1 : 0;

					// 先踢对面那列的 BOT，对面空了再踢我这边的
					if( otherCol == 0 ? ( m_iBot0 > 0 ) : ( m_iBot1 > 0 ) )
					{
						if( otherCol == 0 ) m_iBot0--;
						else m_iBot1--;
					}
					else if( m_iBot0 + m_iBot1 > 0 )
					{
						if( m_iBot1 > 0 ) m_iBot1--;
						else m_iBot0--;
					}
					g_iCrBots = m_iPlayers - 1;
					if( g_iCrBots > 32 ) g_iCrBots = 32;
					EngFuncs::PlayLocalSound( uiSoundLaunch );
				}
			}
			else if( idx == 2 )	// 邀请：加一个 BOT，人数上限 = 本房 maxplayers
			{
				if( g_bRoomHost && m_iPlayers < m_iCap )
				{
					m_iPlayers++;

					// 邀请进来的 BOT 先落我对面那列；对面满 8 行后，再补到我自己这边
					int otherCol2 = m_bSwapTeam ? 1 : 0;

					if( otherCol2 == 0 ? m_iBot0 < 8 : m_iBot1 < 8 )
					{
						if( otherCol2 == 0 ) m_iBot0++;
						else m_iBot1++;
					}
					else if( otherCol2 == 0 ? m_iBot1 < 8 : m_iBot0 < 8 )
					{
						if( otherCol2 == 0 ) m_iBot1++;
						else m_iBot0++;
					}
					else
					{
						m_iPlayers--;		// 两列都满，人数退回去
					}

					g_iCrBots = m_iPlayers - 1;
					if( g_iCrBots > 32 ) g_iCrBots = 32;
					EngFuncs::PlayLocalSound( uiSoundLaunch );
				}
			}
		}

		// 聊天类型按钮循环切换
		if( uiStatic.cursorX >= SX( 413 ) && uiStatic.cursorX <= SX( 445 ) &&
			uiStatic.cursorY >= SY( 721 ) && uiStatic.cursorY <= SY( 753 ) )
			m_iChatType = ( m_iChatType + 1 ) % 3;

		// 背包数字 1..7 点选
		for( int i = 0; i < 7; i++ )
		{
			if( uiStatic.cursorX >= SX( 56 + i * 34 ) && uiStatic.cursorX <= SX( 56 + i * 34 + 31 ) &&
				uiStatic.cursorY >= SY( 485 ) && uiStatic.cursorY <= SY( 485 + 22 ) )
			{
				m_iBag = i + 1;
				break;
			}
		}

		m_iPressBtn = -1;
		return uiSoundNull;
	}

	HIMAGE m_hBg, m_hPanel;
	HIMAGE m_hBagSide;			// 悬停时右侧的 BagBG1
	HIMAGE m_hSide[4];			// BagBG1 窗里：近战武器 + 三个投掷物
	char m_szSide[4][64];
	HIMAGE m_hWp[2];				// 背包内主/副武器图标
	char m_szWp[2][64];
	char m_szMap[32], m_szMode[32];
	int m_iPlayers;
	int m_iBot0;				// 左列（潜伏者）的 BOT 数
	int m_iBot1;				// 右列（保卫者）的 BOT 数
	int m_iCap = 16;
	int m_iRoomNum = 0;
	char m_szRoom[32] = { 0 };
	int m_iChatType;
	int m_iBag;
	int m_iHoverBtn;
	int m_iPressBtn;
	int m_iSel;
};

class CMenuArmory : public CMenuFramework
{
public:
	typedef CMenuFramework BaseClass;

	enum { MODE_HOME = 0, MODE_GRID = 1, MODE_INTRO = 2, MODE_SERVER = 3, MODE_CHANNEL = 4, MODE_ROOM = 5, MODE_GAMEROOM = 6 };

	CMenuArmory() : CMenuFramework( "CMenuArmory" ), m_iMode( MODE_HOME ), m_iCat( 0 ),
		m_iSection( 0 ), m_iCellCount( 0 ), m_iStub( 0 )
	{
		Q_strncpy( m_szMrName, "CF ROOM", sizeof( m_szMrName ) );
		m_szMrPass[0] = 0;
		m_szMrPlr[0] = 0;
	}

	// 面板按 1024x768 设计坐标换算（与仓库页同一套缩放）
	int sQjX( int v ) const { return (int)( v * uiStatic.scaleX ); }
	int sQjY( int v ) const { return (int)( v * uiStatic.scaleY ); }
	int sQjW( int v ) const { return (int)( v * uiStatic.scaleX ); }
	int sQjH( int v ) const { return (int)( v * uiStatic.scaleY ); }

	// 面板每一行在设计坐标里的 y（424x360 原图行距 22，倍 1.28，面板 y=153）
	// 面板实绘矩形（设计坐标）：240,153 / 543x461
	int MrX( float f ) const { return sQjX( 240 ) + (int)( f * sQjW( 543 ) ); }
	int MrY( float f ) const { return sQjY( 153 ) + (int)( f * sQjH( 461 ) ); }
	// 宽高（不是坐标）
	int MrW( float f ) const { return (int)( f * sQjW( 543 ) ); }
	int MrH( float f ) const { return (int)( f * sQjH( 461 ) ); }
	// 原图 424x360 实测：7 个输入框 x150..391，上下边界逐格实测（避免累加漂移）
	float MrBoundary( int i ) const
	{
		static const float b[8] = { 126.0f, 147.0f, 167.0f, 187.0f, 207.0f, 227.0f, 246.0f, 265.0f };
		if( i < 0 ) i = 0;
		if( i > 7 ) i = 7;
		return b[i];
	}
	float MrBoxTopF( int row ) const { return MrBoundary( row ) / 360.0f; }
	float MrBoxBotF( int row ) const { return MrBoundary( row + 1 ) / 360.0f; }
	int MrRowY( int row ) const { return MrY( ( MrBoxTopF( row ) + MrBoxBotF( row ) ) * 0.5f ); }

	// 快速加入面板（UI_QuickJoin/QuickJoinSettingBG.tga 531x338）按 1:1 摆，设计坐标偏移 (246,215)
	// 面板内坐标直接用原图像素，QjX/QjY 折到设计坐标
	int QjX( int v ) const { return sQjX( 246 + v ); }
	int QjY( int v ) const { return sQjY( 215 + v ); }
	bool QjItemRect( int item, int &x0, int &y0, int &x1, int &y1 ) const;
	bool QjItemHit( int item ) const;
	void QjLoadMaps();
	void DrawQuickJoinValues();
	void QjApplyAndEnter();

	void DrawMakeRoomValues();
	bool MrHitRow( int row ) const;
	void MrApplyAndEnter();

	void Char( int key ) override;

	void _Init() override;
	void _VidInit() override;
	void Show() override;
	void Hide() override;
	void Back();
	void Refresh();
	void RefreshHome();
	void SetBackpack( int idx );
	void SetCategory( int cat );
	void SetSection( int sec );
	void SetLeftTabArt( bool bChar );	// 左侧页签切图（角色页签带立绘预览）
	void SetPreviewSide( int side );	// 角色页：保卫者/潜伈者预览切换
	void TogglePreviewSide( void ) { SetPreviewSide( m_bPreviewSide ? 0 : 1 ); }
	void UpdateCharPreview( void );
	void UpdateBgm( void );
	void SetMode( int mode, int cat = 0 );

	// UI_MSG 过场：界面1选服务器、界面2选频道时先弹 MsgWnd，等一会再切下一界面
	void BeginTransition( int nextMode, unsigned int ms = 900 );
	bool InTransition() const { return m_iMsgNext >= 0; }

	// 加入别人的房间：先弹「ENTERING THE GAME ROOM, PLEASE WAIT.」
	void BeginEnterRoom();

	// 开始游戏 / 加入游戏：先弹「ENTERING THE GAME, PLEASE WAIT A MOMENT.」
	void BeginStartGame( const char *map, int bots );

	// 频道 100% 满：弹「服务器已满」提示，必须点 OK 关闭，不切下一界面
	void BeginFullNotice()
	{
		m_iMsgNext = -2;
		m_iMsgStart = uiStatic.realTime;
		m_iMsgPressOk = false;
		EngFuncs::PlayLocalSound( uiSoundLaunch );
	}

	int m_iMsgNext = -1;			// 待切换的目标界面
	unsigned int m_iMsgStart = 0;		// 弹窗起始时间
	unsigned int m_iMsgDur = 900;		// 弹窗停留时长（ms）
	HIMAGE m_hMsgDim = 0, m_hMsgWnd = 0;
	HIMAGE m_hQjBg = 0, m_hQjDim = 0;
	HIMAGE m_hMrBg = 0, m_hMrDim = 0, m_hMrChk = 0;
	int m_iMrHover = -1;			// 创建房间面板内当前悬停的格（0..6）
	bool m_iMsgPressOk = false;
	void SetStub( int stub );
	void EquipCell( int cellIndex );
	void ActivateCard( int card );
	void IntroDone();			// 过场进度满后进入仓库
	void Draw() override;
	const char *Key( int key, int down ) override;
	CMenuBaseItem *HoverItem();	// 当前光标接触的可交互控件
	CMenuBaseItem *m_pHoverSnd = NULL;	// 上次悬停音对应的控件
	int m_iHoverSub = -1;				// 网格/卡片内部的子项，换卡片也要播音

	float			m_flOldSX = 1.0f, m_flOldSY = 1.0f;	// 进仓库前的缩放，退出时还原
	int				m_iChannel = 0;			// 当前频道（决定第三界面的房间表）
	int				m_iServerNo = 1;		// 界面1 选中的服务器编号（1~6）
	char			m_szServerName[32] = { 0 };	// 界面1 选中的服务器名（如 "DeathMatch 3"）
	int				m_iServerMode = 0;		// 界面1选中的模式序号（0~7），决定第三界面以哪种模式为主
	int				m_iGridFrom = MODE_HOME;	// 从哪个界面点开「个人仓库」，返回时回那个界面
	int				m_iStubFrom = MODE_HOME;	// 从哪个界面点开礼包/商城/积分/好友/设置，返回时回那个界面
	CMenuBitmap		bgPic;
	CLeftTab		leftTab;	// 左面板 背包/角色 页签条，可点切换
	CMenuBitmap		charBg;		// 角色页签下的左面板底图 MyCharBg.tga
	CServerPanel	serverPanel;	// ui_Server 服务器列表界面
	CPicState		serverEnter, serverRep, serverExit;

	CChannelPanel	channelPanel;	// ui_Channel 频道列表界面
	CChannelList	channelList;
	CPicState		channelEnter, channelRep;

	CRoomPanel		roomPanel;	// ui_RoomList 房间列表界面
	CRoomList		roomList;

	// 创建房间 -> 快速加入/房间设置面板（UI_QuickJoin/QuickJoinSettingBG.tga）
	bool			m_bQuickJoin = false;
	// 快速加入面板的状态（原图 531x338 内坐标）
	int				m_iQjHover = -1;		// 当前悬停项：0 游戏模式 1 地图名 2 最少人员 3..10 复选框
	int				m_iQjMode = 0;			// 游戏模式：与 CreateGame.cpp 八种一致
	int				m_iQjMap = 0;			// 地图名在 maps.lst 里的序号
	int				m_iQjMapCount = 0;
	bool			m_bQjPlay = true;		// 游戏中
	bool			m_bQjWait = true;		// 等待中
	bool			m_bQjMd[6];			// 普通赛/爆头/狙击/散弹/手枪/刀战
	char			m_szQjMin[8];			// 最少人员输入
	char			m_szQjMaps[64][32];
	int				m_iQjField = -1;		// 正在输入：0=最少人员
	HIMAGE			m_hQjChk = 0;
	// 创建房间 -> 房间设置面板（UI_Channel/MakeroomBG.tga）
	bool			m_bMakeRoom = false;
	// 面板里可编辑的设定（确认后写进 g_szCr* / g_iCr*）
	char			m_szMrName[32];
	char			m_szMrPass[24];

	int				m_iMrMode = 0;		// 比赛类型：0..7，与 CreateGame.cpp 八种模式一致
	int				m_iMrRule = 0;		// 胜利规则：0=胜场 1=时间
	int				m_iMrTarget = 3;	// 胜利目标
	int				m_iMrPlayers = 32;	// maxplayers（本地听图固定 32）
	char			m_szMrPlr[8];		// BOT 数量的输入缓冲（旧界面 BOT Quota：0..32）
	bool			m_bMrSpec = true;	// 观战模式
	int				m_iMrField = -1;	// 正在输入的行：0=房间名 1=胜利目标 2=比赛人员 3=密码
	bool			m_bMrPressOk = false;
	CRoomInfo		roomInfo;
	CPicState		roomEnter, roomMake, roomMission, roomTutorial, roomQuick, roomQuickSet;
	CGameRoomPanel	gameRoom;	// 第四界面：进入别人房间（RoomBG）
	CServerMode		serverMode;	// ui_Server 页的游戏模式切换
	CSectionBar		sectionBar;

	CPicState		gnb[4];
	CPicState		topIcon[4];
	CPicState		tabPri, tabSec, tabKni, tabGrn;
	CPageHint		viewHint;	// 道具页空分类提示
	CPicState		bag[7];
	CTextButton		uneq[7];	// 0..2 装备槽，3..5 三个雷位各自一个“解除”

	CWeaponGrid		view;
	CCharPreview	charPreview;
	CPicState		grBtn, blBtn, repairAll;	// 角色页：保卫者/潜伏者、维修所有
	int				m_iSubTab = 0;				// 角色页二级页签：0 角色 1 头 2 上衣 3 裤子
	bool			m_bPreviewSide = false;		// false=保卫者立绘 true=潜伏者立绘
	int				m_iChipHoverSuppress = 0;	// 刚点过阵营牌的那几帧不认悬停，避免点完变 Focus
	int				m_iDirtyRefresh = 0;		// 切回仓库时延后一帧再刷，防止首帧武器图标还没加载
	bool			m_bEnterRoomAfterMsg = false;	// MsgWnd 走完后要真的进房间
	bool			m_bStartGameAfterMsg = false;	// MsgWnd 走完后要真的开始游戏
	char			m_szStartMap[64] = { 0 };
	int				m_iStartBots = -1;
	CLoadoutCards	cards;
	CArmoryEquipped	equipped;
	CStubPage		stub;

	CIntroSplash	introArt;	// 全屏 LobbyHome 过场图
	CIntroHint		introHint;

	CMenuPicButton	back;

	int m_iMode;
	int m_iCat;
	int m_iSection;
	int m_iCellCount;
	int m_iStub;

	int m_cellSlot[MAX_CELLS];
	int m_cellVal[MAX_CELLS];

private:
	void UpdateTabs();
	void UpdateGnb();
	void UpdateUneq();	// 解除按钮只在该槽有装备时显示
};




void CChannelList::Activate( int row )
{
	m_iSel = row;

	// 进频道 = 进第三界面（房间列表），并记录频道号 -> 每个频道一套房间表
	if( m_pPage )
	{
		// 频道负载 100% = 满员：弹提示并拦住，不进房间页
		if( m_iLoad10[row] >= 1000 )
		{
			m_pPage->BeginFullNotice();
			return;
		}

		m_pPage->m_iChannel = row;
		m_pPage->BeginTransition( CMenuArmory::MODE_ROOM );	// 先弹 MsgWnd 再进房间页
	}
}

const char *CChannelList::Key( int key, int down )
{
	if( key != K_MOUSE1 )
		return 0;

	if( down )
	{
		if( !( iFlags & QMF_HASMOUSEFOCUS ) )
			return uiSoundNull;

		int row;

		if( Hit( uiStatic.cursorX, uiStatic.cursorY, row ) )
		{
			m_bHold = true;
			m_iPressY = uiStatic.cursorY;
			m_iPressRow = row;
		}

		return uiSoundNull;
	}

	if( m_bHold )
	{
		m_bHold = false;

		int dy = uiStatic.cursorY - m_iPressY;

		if( dy > -14 && dy < 14 && m_iPressRow >= 0 )
		{
			if( m_iSel == m_iPressRow && uiStatic.realTime - m_flLastTap <= 400.0f )
			{
				m_flLastTap = 0;
				Activate( m_iPressRow );
			}
			else
			{
				m_iSel = m_iPressRow;
				m_flLastTap = uiStatic.realTime;
			}
		}

		m_iPressRow = -1;
	}

	return uiSoundNull;
}

void CServerMode::Activate( int row, int col )
{
	Entry e = At( row, col );

	m_iSelRow = row;
	m_iSelCol = col;
	EngFuncs::CvarSetString( "mp_gamemode", CodeOf( e.name ) );

	// 点一格 = 进下一个界面（ui_Channel 频道列表页）
	// 记下这一格的模式序号（48 条 = 8 模式 x 6 编号），第三界面按它出房
	if( m_pPage )
	{
		m_pPage->m_iServerMode = ( row * 2 + col ) / 6;
		m_pPage->m_iServerNo = ( row * 2 + col ) % 6 + 1;
		Q_strncpy( m_pPage->m_szServerName, e.name, sizeof( m_pPage->m_szServerName ) );
		m_pPage->BeginTransition( CMenuArmory::MODE_CHANNEL );	// 先弹 MsgWnd 再进频道页
	}
}

const char *CServerMode::Key( int key, int down )
{
	if( key == K_MWHEELUP )
	{
		if( down ) ScrollRows( -1 );
		return uiSoundNull;
	}

	if( key == K_MWHEELDOWN )
	{
		if( down ) ScrollRows( 1 );
		return uiSoundNull;
	}

	if( key != K_MOUSE1 )
		return 0;

	if( down )
	{
		if( !( iFlags & QMF_HASMOUSEFOCUS ) )
			return uiSoundNull;

		if( InUpArrow( uiStatic.cursorX, uiStatic.cursorY ) )
		{
			ScrollRows( -1 );
			return uiSoundNull;
		}

		if( InDownArrow( uiStatic.cursorX, uiStatic.cursorY ) )
		{
			ScrollRows( 1 );
			return uiSoundNull;
		}

		if( InTrack( uiStatic.cursorX, uiStatic.cursorY ) )
		{
			m_bSliding = true;
			ApplyThumb( uiStatic.cursorY );
			return uiSoundNull;
		}

		int row, col;

		if( Hit( uiStatic.cursorX, uiStatic.cursorY, row, col ) )
		{
			m_bHold = true;
			m_flDrag = 0;
			m_iPressY = uiStatic.cursorY;
			m_iPressRow = row;
			m_iPressCol = col;
		}

		return uiSoundNull;
	}

	if( m_bSliding )
	{
		m_bSliding = false;
		return uiSoundNull;
	}

	if( m_bHold )
	{
		m_bHold = false;

		int dy = uiStatic.cursorY - m_iPressY;

		// 没有拖动才算一次点击，避免滑动列表误进服务器
		if( dy > -14 && dy < 14 && m_iPressRow >= 0 )
		{
			if( m_iSelRow == m_iPressRow && m_iSelCol == m_iPressCol &&
				uiStatic.realTime - m_flLastTap <= 400.0f )
			{
				// 双击同一格才进下一个界面
				m_flLastTap = 0;
				Activate( m_iPressRow, m_iPressCol );
			}
			else
			{
				// 第一次点击：只选中（青框），不进入
				m_iSelRow = m_iPressRow;
				m_iSelCol = m_iPressCol;
				m_flLastTap = uiStatic.realTime;
			}
		}

		m_iPressRow = -1;
		m_iPressCol = -1;
	}

	return uiSoundNull;
}

char CRoomList::g_szRoomMap[64][32];
int CRoomList::g_iRoomMapCount = 0;

const char *CRoomList::Key( int key, int down )
{
	if( key != K_MOUSE1 )
		return 0;

	if( down )
	{
		if( !( iFlags & QMF_HASMOUSEFOCUS ) )
			return uiSoundNull;

		// 右侧下拉条：箭头点一下滚一行，滑块按住拖动
		if( MaxOffset() > 0 )
		{
			if( InUpArrow( uiStatic.cursorX, uiStatic.cursorY ) )
			{
				ScrollRows( -1 );
				return uiSoundNull;
			}

			if( InDownArrow( uiStatic.cursorX, uiStatic.cursorY ) )
			{
				ScrollRows( 1 );
				return uiSoundNull;
			}

			if( InTrack( uiStatic.cursorX, uiStatic.cursorY ) )
			{
				m_bSliding = true;
				ApplyThumb( uiStatic.cursorY );
				return uiSoundNull;
			}
		}

		m_bHold = true;
		m_iPressY = uiStatic.cursorY;
		m_flDrag = 0.0f;

		int row;
		if( Hit( uiStatic.cursorX, uiStatic.cursorY, row ) )
		{
			// 双击房间行 = 进入别人房间（第四界面）
			if( m_iLastRow == row && ( uiStatic.realTime - m_flLastClick ) < 450.0f )
			{
				m_iSel = row;
				m_iLastRow = -1;
				m_flLastClick = 0;
				m_bHold = false;

				// 只有「满员且在游戏中」的房间进不去：停在选中状态、只响一下提示音
				CRoomList::Room r = At( row );
				if( r.cur >= r.cap && r.status == 1 )
				{
					EngFuncs::PlayLocalSound( uiSoundLaunch );
					return uiSoundNull;
				}

				RoomEnterGameRoom();
				return uiSoundNull;
			}

			m_iSel = row;
			m_bPicked = true;
			m_iLastRow = row;
			m_flLastClick = uiStatic.realTime;
		}

		return uiSoundNull;
	}

	m_bSliding = false;
	m_bHold = false;
	m_flDrag = 0.0f;

	return uiSoundNull;
}

void CLeftTab::Draw()
{
	bool bChar = m_bCharTab;

	static HIMAGE hW = 0, hC = 0;
	if( !hW ) hW = EngFuncs::PIC_Load( "gfx/shell/armory/WeaponLeftTab.tga" );
	if( !hC ) hC = EngFuncs::PIC_Load( "gfx/shell/armory/CharLeftTab.tga" );

	HIMAGE h = bChar ? hC : hW;
	if( !h ) return;

	EngFuncs::PIC_Set( h, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( m_scPos, m_scSize );
}

const char *CLeftTab::Key( int key, int down )
{
	if( key != K_MOUSE1 || !m_pPage )
		return 0;

	if( down )
		return uiSoundNull;

	if( iFlags & QMF_HASMOUSEFOCUS )
	{
		// 页面内相对位置：左 38% 是“背包”，其余是“角色”。
		// 只切换页签图（WeaponLeftTab / CharLeftTab），不切仓库页面内容。
		float fx = ( float )( uiStatic.cursorX - m_scPos.x ) / ( float )m_scSize.w;

		// 左半区回武器页，右半区进角色页（SetSection 内部会同步左面板）
		m_pPage->SetSection( fx >= 0.38f ? 1 : 0 );
	}

	return uiSoundNull;
}

// 点开礼包/商城/积分/好友/设置这些 stub 页：记住来源界面，
// 返回时原路退回（界面1/2/3/房间内），不再落到空主页
static void ArmoryEnterStub( int stubValue )
{
	if( !g_pArmory ) return;

	int from = g_pArmory->m_iMode;

	// 已经停在某个独立页里互跳时，别把来源界面改成“仓库主页”，
	// 保留最初从界面1/2/3/房间内进来的那个页面
	if( g_pArmory->m_iStub == 0 )
		g_pArmory->m_iStubFrom = from;

	// 从全屏列表页进来先回主页底图，否则 stub 会被列表底图盖住
	if( from == CMenuArmory::MODE_SERVER ||
		from == CMenuArmory::MODE_CHANNEL ||
		from == CMenuArmory::MODE_ROOM ||
		from == CMenuArmory::MODE_GAMEROOM )
		g_pArmory->SetMode( CMenuArmory::MODE_HOME, 0 );

	g_pArmory->SetStub( stubValue );
}

static void IconCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( !g_pArmory ) return;

	int idx = (int)(intptr_t)pExtra;

	switch( idx )
	{
	case 1:	// 好友
		ArmoryEnterStub( 6 );
		break;
	case 2:	// 设置
		ArmoryEnterStub( 7 );
		break;
	case 3:	// 交叉 = 退出游戏
		EngFuncs::ClientCmd( TRUE, "quit" );
		break;
	default:	// 返回：房间页 -> 频道页；频道页 -> 服务器页；服务器页 -> 仓库主页；其余离开仓库
		if( g_pArmory->m_iMode == CMenuArmory::MODE_GAMEROOM )
		{
			g_bCreatedRoom = false;		// 离开自己建的房间，回到普通房间数据
			g_pArmory->SetMode( CMenuArmory::MODE_ROOM, 0 );
		}
		else if( g_pArmory->m_iMode == CMenuArmory::MODE_ROOM )
			g_pArmory->SetMode( CMenuArmory::MODE_CHANNEL, 0 );
		else if( g_pArmory->m_iMode == CMenuArmory::MODE_CHANNEL )
			g_pArmory->SetMode( CMenuArmory::MODE_SERVER, 0 );
		else if( g_pArmory->m_iMode == CMenuArmory::MODE_SERVER )
			g_pArmory->SetMode( CMenuArmory::MODE_HOME, 0 );
		else
			g_pArmory->Back();
		break;
	}
}

static void ServerCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( !g_pArmory ) return;

	int idx = (int)(intptr_t)pExtra;

	switch( idx )
	{
	case 1:	// 进入服务器 -> ui_Channel 频道列表（按当前高亮/选中的模式出房）
	{
		int cell = g_pArmory->serverMode.m_iSelRow * 2 + g_pArmory->serverMode.m_iSelCol;
		g_pArmory->m_iServerMode = cell / 6;
		g_pArmory->m_iServerNo = cell % 6 + 1;

		{
			int row = g_pArmory->serverMode.m_iSelRow, col = g_pArmory->serverMode.m_iSelCol;
			CServerMode::Entry e = CServerMode::At( row, col );
			Q_strncpy( g_pArmory->m_szServerName, e.name, sizeof( g_pArmory->m_szServerName ) );
		}
		g_pArmory->BeginTransition( CMenuArmory::MODE_CHANNEL );	// 先弹 MsgWnd 再进频道页
		break;
	}
	case 2:	// 刷新：静态列表，无实际操作
		break;
	case 3:	// 关闭：频道页回服务器列表，服务器页回主菜单
		if( g_pArmory->m_iMode == CMenuArmory::MODE_CHANNEL )
		{
			g_pArmory->SetMode( CMenuArmory::MODE_SERVER, 0 );
			break;
		}

		g_pArmory->Hide();
		UI_Main_Menu();
		break;
	}
}

static void RoomEnterGameRoom( void )
{
	if( !g_pArmory ) return;

	if( g_bCreatedRoom )
	{
		EngFuncs::CvarSetString( "mp_gamemode", g_szCrCode );
	}
	else
	{
		CRoomList::Room r = g_pArmory->roomList.At( g_pArmory->roomList.m_iSel );
		EngFuncs::CvarSetString( "mp_gamemode", CRoomList::CodeOf( r.mode ) );
	}

	g_pArmory->leftTab.m_bCharTab = false;
	g_pArmory->roomList.m_iLock = g_bCreatedRoom ? -1 : g_pArmory->roomList.m_iSel;
	g_pArmory->SetMode( CMenuArmory::MODE_GAMEROOM, 0 );
}

static void RoomMakeCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf; ( void )pExtra;

	if( !g_pArmory ) return;

	// 创建房间：先弹「创建房间」设置面板，确定后才以房主身份进界面4
	g_pArmory->m_bMakeRoom = true;
	g_bModalPanel = true;
	g_pArmory->m_iMrHover = -1;
	g_pArmory->m_iMrField = -1;
	UI_EnableTextInput( false );
}

// 快速加入（Quickjoin / QuickJoinSetting）：弹「设置快速加入」面板
static void QuickJoinCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf; ( void )pExtra;

	if( !g_pArmory ) return;

	g_pArmory->m_bQuickJoin = true;
	g_pArmory->QjLoadMaps();
	g_pArmory->m_iQjHover = -1;
	g_pArmory->m_iQjField = -1;
	UI_EnableTextInput( false );
	g_bModalPanel = true;
}

static void RoomCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( !g_pArmory ) return;

	int idx = (int)(intptr_t)pExtra;

	switch( idx )
	{
	case 1:	// 进入房间 -> 写入所选房间的模式，再进个人仓库装备页
	{
		// 别人的房间：先弹「ENTERING THE GAME ROOM, PLEASE WAIT.」提示窗，再进房间
		if( g_pArmory->m_iMode == CMenuArmory::MODE_ROOM )
		{
			g_bRoomHost = false;
			g_pArmory->BeginEnterRoom();
			break;
		}

		g_bRoomHost = false;	// 双击别人的房间 = 普通玩家，按钮是「准备」
		RoomEnterGameRoom();
		break;
	}
	default:
		break;
	}
}

static void GameRoomJoinRequest( void )
{
	if( !g_pArmory ) return;

	g_pArmory->m_iGridFrom = g_pArmory->m_iMode;
	g_pArmory->leftTab.m_bCharTab = false;
	g_pArmory->SetMode( CMenuArmory::MODE_GRID, 0 );
}

static void ChannelCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( !g_pArmory ) return;

	int idx = (int)(intptr_t)pExtra;

	switch( idx )
	{
	case 1:	// 进入频道 -> 房间列表页（用当前选中的频道）
		if( g_pArmory->channelList.m_iSel >= 0 )
			g_pArmory->m_iChannel = g_pArmory->channelList.m_iSel;
		g_pArmory->BeginTransition( CMenuArmory::MODE_ROOM );	// 先弹 MsgWnd 再进房间页
		break;
	case 2:	// 刷新：重新随机各频道负载
		g_pArmory->channelList.Randomize();
		break;
	}
}

static void GnbCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( !g_pArmory ) return;

	int idx = (int)(intptr_t)pExtra;

	switch( idx )
	{
	case 1:	// 个人仓库 -> 装备武器
		// 已经停在个人仓库装备页时再点一下，什么都不做（不重置页签/滚动）
		if( g_pArmory->m_iMode == CMenuArmory::MODE_GRID && g_pArmory->m_iStub == 0 )
			break;

		// 每次点“个人仓库”都从默认“背包”页签开始，不保留上次的 MyCharBg
		if( g_pArmory->m_iStub != 0 )
		{
			// 正停在超值礼包/游戏商城/积分商城：直接沿用这一页当初的来源
			// （服务器 / 频道 / 房间列表 / 房间内），仓库返回时跳过商城页回列表
			int from = g_pArmory->m_iStubFrom;

			if( from == CMenuArmory::MODE_SERVER || from == CMenuArmory::MODE_CHANNEL ||
				from == CMenuArmory::MODE_ROOM || from == CMenuArmory::MODE_GAMEROOM )
				g_pArmory->m_iGridFrom = from;
			else if( from == CMenuArmory::MODE_HOME )
				g_pArmory->m_iGridFrom = CMenuArmory::MODE_HOME;

			g_pArmory->m_iStub = 0;
		}
		else
		{
			// 记下是从哪个界面进来的，仓库返回时原路退回
			g_pArmory->m_iGridFrom = g_pArmory->m_iMode;
		}
		g_pArmory->leftTab.m_bCharTab = false;
		g_pArmory->SetMode( CMenuArmory::MODE_GRID, 0 );
		break;
	default:	// 超值礼包 / 游戏商城 / 积分商城
		// 已经在这个 stub 页时再点一下，什么都不做
		if( g_pArmory->m_iStub == idx + 1 )
			break;

		ArmoryEnterStub( idx + 1 );
		break;
	}
}

static void TabCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( g_pArmory ) g_pArmory->SetCategory( (int)(intptr_t)pExtra );
}

static void BagCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;

	if( g_pArmory ) g_pArmory->SetBackpack( (int)(intptr_t)pExtra );
}

static void ArmoryEquip( int cellIndex )
{
	if( g_pArmory ) g_pArmory->EquipCell( cellIndex );
}

static void ArmoryCard( int cardIndex )
{
	if( g_pArmory ) g_pArmory->ActivateCard( cardIndex );
}

static void ArmorySection( int sec )
{
	if( g_pArmory ) g_pArmory->SetSection( sec );
}

static void ArmoryUnequip( int slot )
{
	char key[64];

	if( slot < 0 )
	{
		// 三个雷位共用一个解除
		for( int i = 3; i <= 5; i++ )
		{
			BuildKey( key, sizeof( key ), g_iArmoryBp, g_Slots[i].suffix );
			EngFuncs::CvarSetString( key, "" );
		}
	}
	else if( slot <= 6 )
	{
		BuildKey( key, sizeof( key ), g_iArmoryBp, g_Slots[slot].suffix );
		EngFuncs::CvarSetString( key, ( slot == 6 ) ? "0" : ( ( slot == 2 ) ? "weapon_knife" : "" ) );
	}

	if( g_pArmory )
		g_pArmory->Refresh();
}



static void ArmoryRepair( int cell )
{
	if( !g_pArmory ) return;

	int d = g_pArmory->view.Durability( cell );

	if( d >= 100 )
		Con_Printf( "Durability is already full, no repair needed.\n" );
	else
	{
		g_pArmory->view.SetDurability( cell, 100 );
		Con_Printf( "Repair complete, durability restored to 100%%.\n" );
	}
}

static void ArmoryCharPick( int i, int side )
{
	if( i < 0 || i >= CHAR_MAX ) return;

	char key[64];
	CharMakeKey( key, sizeof( key ), i, side ? 1 : 0 );

	EngFuncs::CvarSetString( "cl_character", key );
	Con_Printf( "Using character: %s (%s)\n", g_Chars[i].name, side ? "Terrorist" : "CT" );

	if( g_pArmory ) g_pArmory->Refresh();
}

// 房间页点阵营横幅时调用：把 cl_character 的阵营后缀换掉，并同步仓库里装备中的角色卡
static void ArmorySetCharSide( int side )
{
	side = side ? 1 : 0;

	int i = CharSelected();

	if( i < 0 || i >= CHAR_MAX )
		return;

	char key[64];
	CharMakeKey( key, sizeof( key ), i, side );

	EngFuncs::CvarSetString( "cl_character", key );
	Con_Printf( "Room team switch: %s -> %s\n", g_Chars[i].name, side ? "Terrorist" : "CT" );

	if( !g_pArmory )
		return;

	// 和角色页点保卫/潜伏按钮走同一条路：改立绘预览 + 阵营牌 + 装备角色卡阵营位，
	// 只是不 Show 任何仓库画件，所以停在房间页不会跳走
	g_pArmory->SetPreviewSide( side );

	g_pArmory->Refresh();	// MODE_GRID 里才真的重建；房间页会被 Refresh 的早退挡掉
}

static void ArmoryCharDestroy( int i )
{
	CharDestroyOne( i );

	if( g_pArmory ) g_pArmory->Refresh();
}

static void CharSideCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;
	if( !g_pArmory ) return;

	int side = (int)( intptr_t )pExtra;

	if( side < 0 )
		g_pArmory->TogglePreviewSide();	// 点当前那张牌：切到另一边
	else
		g_pArmory->SetPreviewSide( side );
}

static void RepairAllCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;
	( void )pExtra;

	if( !g_pArmory ) return;

	for( int i = 0; i < MAX_CELLS; i++ )
		g_pArmory->view.SetDurability( i, 100 );

	Con_Printf( "All equipment durability repaired.\n" );
}

// ------------------------------------------------------------ page body
void CStubPage::Draw()
{
	if( !m_pPage )
		return;

	int idx = m_pPage->m_iStub;

	if( !idx )
		return;

	const char *msg = ( idx == 2 ) ? "SHOP" : ( idx == 3 ) ? "POINT MALL" :
		( idx == 4 ) ? "CHARACTER" : ( idx == 5 ) ? "EDIT" : ( idx == 6 ) ? "FRIENDS" :
		( idx == 7 ) ? "SETTINGS" : "GACHA SHOP";

	Point box( (int)( GRID_X * uiStatic.scaleX ), (int)( GRID_Y * uiStatic.scaleY ) );
	Size boxSize( (int)( GRID_W * uiStatic.scaleX ), (int)( GRID_H * uiStatic.scaleY ) );

	UI_FillRect( box, boxSize, PackRGBA( 0, 0, 0, 150 ) );

	Point tPos( box.x, box.y + boxSize.h / 2 - (int)( 40 * uiStatic.scaleY ) );

	UI_DrawString( uiStatic.hBigFont, tPos, Size( boxSize.w, 60 ), msg,
		PackRGBA( 255, 226, 150, 255 ), 40, QM_CENTER, ETF_SHADOW );

	UI_DrawString( font, Point( box.x, tPos.y + 70 ), Size( boxSize.w, 30 ), "Coming soon",
		PackRGBA( 200, 200, 200, 255 ), 26, QM_CENTER, ETF_SHADOW );
}

void CMenuArmory::UpdateUneq()
{
	// uneq[0..2] = 主/副/近身，uneq[3..5] = 三个雷位（m_iSlot = 3..5）
	for( int i = 0; i < 7; i++ )
	{
		bool has = false;

		if( m_iMode == MODE_GRID && m_iSection == 0 && i < 6 )
		{
			int v = SlotValue( i );
			has = ( v > 0 && g_Slots[i].values[v] && g_Slots[i].values[v][0] );
		}

		if( has ) uneq[i].Show();
		else uneq[i].Hide();
	}
}

void CMenuArmory::SetLeftTabArt( bool bChar )
{
	leftTab.m_bCharTab = bChar;

	// 背包数字只在“背包”页签下出现，切到角色页签图时隐藏
	for( int i = 0; i < 7; i++ )
	{
		if( bChar ) bag[i].Hide();
		else bag[i].Show();
	}

	// 左面板本体：背包页签显示装备展示格，角色页签换成 MyCharBg.tga
	if( bChar )
	{
		charBg.Show();
		equipped.Hide();
		uneq[0].Hide(); uneq[1].Hide(); uneq[2].Hide();

		// 立绘框：角色页签才显示（之前只 Hide 过、从没 Show，所以一直空着）
		UpdateCharPreview();
		charPreview.Show();
	}
	else
	{
		charBg.Hide();
		charPreview.Hide();
		equipped.Show();
		UpdateUneq();
	}
}

void CMenuArmory::UpdateCharPreview( void )
{
	int i = CharSelected();

	if( i < 0 || i >= CHAR_MAX )
	{
		charPreview.SetArt( "" );
		return;
	}

	const char *art = g_Chars[i].art;

	// 保卫者/潜伏者切换：有另一阵营立绘就换，没有就保持原样
	if( m_bPreviewSide && g_Chars[i].artBL[0] )
		art = g_Chars[i].artBL;

	charPreview.SetArt( art );
}

void CMenuArmory::SetPreviewSide( int side )
{
	m_bPreviewSide = ( side != 0 );
	m_iChipHoverSuppress = 40;	// 点完后短暂禁止悬停判定

	grBtn.SetActive( !m_bPreviewSide );
	blBtn.SetActive( m_bPreviewSide );

	// 左边这两个按钮同样改的是角色阵营，直接写回，避免和卡片上的牌子打架
	int i = CharSelected();

	if( i >= 0 && i < CHAR_MAX )
	{
		char key[64];
		CharMakeKey( key, sizeof( key ), i, m_bPreviewSide ? 1 : 0 );
		EngFuncs::CvarSetString( "cl_character", key );

		for( int c = 0; c < view.m_iCount; c++ )
		{
			if( view.m_bEquipped[c] )
				view.m_iCharSide[c] = m_bPreviewSide ? 1 : 0;
		}
	}

	UpdateCharPreview();
}

void CMenuArmory::UpdateTabs()
{
	if( m_iSection == 1 )
	{
		// 角色页二级页签：角色 / 头 / 上衣 / 裤子
		tabPri.SetRect( 500, TAB_Y, 78, TAB_H );
		tabSec.SetRect( 583, TAB_Y, 78, TAB_H );
		tabKni.SetRect( 665, TAB_Y, 95, TAB_H );
		tabGrn.SetRect( 764, TAB_Y, 95, TAB_H );

		tabPri.Setup3( "gfx/shell/armory/CharTab2Up.tga", "gfx/shell/armory/CharTab2Focus.tga", "gfx/shell/armory/CharTab2Down.tga" );
		tabSec.Setup3( "gfx/shell/armory/HeadTabU.tga",  "gfx/shell/armory/HeadTabF.tga",  "gfx/shell/armory/HeadTabD.tga" );
		tabKni.Setup3( "gfx/shell/armory/UpperTabU.tga", "gfx/shell/armory/UpperTabF.tga", "gfx/shell/armory/UpperTabD.tga" );
		tabGrn.Setup3( "gfx/shell/armory/LowerTabU.tga", "gfx/shell/armory/LowerTabF.tga", "gfx/shell/armory/LowerTabD.tga" );

		tabPri.SetActive( m_iSubTab == 0 );
		tabSec.SetActive( m_iSubTab == 1 );
		tabKni.SetActive( m_iSubTab == 2 );
		tabGrn.SetActive( m_iSubTab == 3 );
	}
	else if( m_iSection == 2 )
	{
		// 道具页二级页签：功能道具 / 名片 / 喷漆（素材原生 75/62x25）
		tabPri.Setup3( ART_ITFUNC_UP, ART_ITFUNC_F, ART_ITFUNC_D );
		tabSec.Setup3( ART_ITCARD_UP, ART_ITCARD_F, ART_ITCARD_D );
		tabKni.Setup3( ART_ITSPRAY_UP, ART_ITSPRAY_F, ART_ITSPRAY_D );

		tabPri.SetActive( m_iCat == 0 );
		tabSec.SetActive( m_iCat == 1 );
		tabKni.SetActive( m_iCat == 2 );

		tabPri.SetRect( 500, TAB_Y, 75, TAB_H );
		tabSec.SetRect( 583, TAB_Y, 62, TAB_H );
		tabKni.SetRect( 653, TAB_Y, 62, TAB_H );
		tabGrn.Hide();
	}
	else
	{
		// 武器页恢复 主武器/副武器/近战/投掷
		tabPri.SetRect( 500, TAB_Y, 78, TAB_H );
		tabSec.SetRect( 583, TAB_Y, 78, TAB_H );
		tabKni.SetRect( 665, TAB_Y, 95, TAB_H );
		tabGrn.SetRect( 764, TAB_Y, 95, TAB_H );

		tabPri.Setup3( "gfx/shell/armory/MainTabUp.tga",  "gfx/shell/armory/MainTabFocus.tga",  "gfx/shell/armory/MainTabDown.tga" );
		tabSec.Setup3( "gfx/shell/armory/SubTabUp.tga",   "gfx/shell/armory/SubTabFocus.tga",   "gfx/shell/armory/SubTabDown.tga" );
		tabKni.Setup3( "gfx/shell/armory/KnifeTabUp.tga", "gfx/shell/armory/KnifeTabFocus.tga", "gfx/shell/armory/KnifeTabDown.tga" );
		tabGrn.Setup3( "gfx/shell/armory/ThrowTabUp.tga", "gfx/shell/armory/ThrowTabFocus.tga", "gfx/shell/armory/ThrowTabDown.tga" );

		tabPri.SetActive( m_iCat == 0 );
		tabSec.SetActive( m_iCat == 1 );
		tabKni.SetActive( m_iCat == 2 );
		tabGrn.SetActive( m_iCat == 3 );
	}

	// 背包数字：仅“背包页签图 + 武器分区 + 网格模式”时显示
	bool bagVisible = ( m_iMode == MODE_GRID && m_iSection == 0 && !leftTab.m_bCharTab );

	for( int i = 0; i < 7; i++ )
	{
		bag[i].SetActive( g_iArmoryBp == i + 1 );

		if( bagVisible ) bag[i].Show();
		else bag[i].Hide();
	}
}

CMenuBaseItem *CMenuArmory::HoverItem()
{
	// 面板盖住时，底下的房间列表不再参与悬停（不出 BT_H、不亮 ListEffect）
	if( m_bMakeRoom || m_bQuickJoin )
		return NULL;

	for( int i = 0; i < m_numItems; i++ )
	{
		CMenuBaseItem *it = m_pItems[i];
		if( !it || !it->IsVisible() ) continue;
		if( it->iFlags & QMF_INACTIVE ) continue;

		// 纯展示控件不参与按钮音
		if( it == &bgPic || it == &leftTab || it == &equipped ||
			it == &introArt || it == &introHint || it == &stub )
			continue;

		if( UI_CursorInRect( it->GetRenderPosition(), it->GetRenderSize() ) )
			return it;
	}
	return NULL;
}

const char *CMenuArmory::Key( int key, int down )
{
	// 满员提示弹窗：只有 OK 按钮可点，点完关掉、留在频道列表
	if( m_iMsgNext == -2 )
	{
		if( key == K_MOUSE1 )
		{
			int ox = (int)( 475 * uiStatic.scaleX ), oy = (int)( 504 * uiStatic.scaleY );
			int ow = (int)( 74 * uiStatic.scaleX ), oh = (int)( 31 * uiStatic.scaleY );
			bool in = ( uiStatic.cursorX >= ox && uiStatic.cursorX <= ox + ow &&
				uiStatic.cursorY >= oy && uiStatic.cursorY <= oy + oh );

			if( in )
			{
				if( down )
				{
					m_iMsgPressOk = true;
					EngFuncs::PlayLocalSound( uiSoundLaunch );
				}
				else if( m_iMsgPressOk )
				{
					m_iMsgPressOk = false;
					m_iMsgNext = -1;	// 关掉弹窗，不切界面
				}
			}
			else if( !down )
			{
				m_iMsgPressOk = false;
			}
		}

		return uiSoundNull;
	}

	// 创建房间的「房间设置」面板：行内改值 + 确定 / 取消
	if( m_bMakeRoom && m_iMode == MODE_ROOM )
	{
		// 原图按钮：确定 x140..204 取消 x219..283，y288..311（424x360）
		bool ok = ( uiStatic.cursorX >= MrX( 138.0f / 424.0f ) && uiStatic.cursorX <= MrX( 206.0f / 424.0f ) &&
			uiStatic.cursorY >= MrY( 284.0f / 360.0f ) && uiStatic.cursorY <= MrY( 315.0f / 360.0f ) );
		bool cancel = ( uiStatic.cursorX >= MrX( 217.0f / 424.0f ) && uiStatic.cursorX <= MrX( 285.0f / 424.0f ) &&
			uiStatic.cursorY >= MrY( 284.0f / 360.0f ) && uiStatic.cursorY <= MrY( 315.0f / 360.0f ) );

		if( key == K_BACKSPACE && down )
		{
			switch( m_iMrField )
			{
			case 0:
				if( m_szMrName[0] ) m_szMrName[strlen( m_szMrName ) - 1] = 0;
				break;

			}

			return uiSoundNull;
		}

		if( key == K_ESCAPE && down )
		{
			m_bMakeRoom = false;
			m_iMrField = -1;
			m_iMrHover = -1;
			UI_EnableTextInput( false );
			return uiSoundNull;
		}

		if( key != K_MOUSE1 )
			return uiSoundNull;

		if( down )
		{
			if( ok )
			{
				m_bMrPressOk = true;
				EngFuncs::PlayLocalSound( uiSoundLaunch );
			}
			else if( cancel )
			{
				EngFuncs::PlayLocalSound( uiSoundLaunch );
			}
			else
			{
				// 行：0 房间名 1 比赛类型 2 胜利规则 3 胜利目标 4 比赛人员 5 观战模式 6 密码
				for( int row = 0; row < 7; row++ )
				{
					if( !MrHitRow( row ) ) continue;

					if( row == 1 )
					{
						m_iMrMode = ( m_iMrMode + 1 ) & 7;
						EngFuncs::PlayLocalSound( uiSoundLaunch );
					}
					else if( row == 2 )
					{
						m_iMrRule ^= 1;
						EngFuncs::PlayLocalSound( uiSoundLaunch );
					}
					else if( row == 5 )
					{
						m_bMrSpec = !m_bMrSpec;
						EngFuncs::PlayLocalSound( uiSoundLaunch );
					}
					else
					{
						// 行 0 房间名 / 3 胜利目标 / 4 比赛人员 / 6 密码
						m_iMrField = ( row == 0 ) ? 0 : ( row == 3 ) ? 1 : ( row == 4 ) ? 2 : 3;
						UI_EnableTextInput( true );
					}

					break;
				}
			}

			return uiSoundNull;
		}

		// 抬起
		if( ok && m_bMrPressOk )
		{
			m_bMrPressOk = false;
			MrApplyAndEnter();
		}
		else if( cancel )
		{
			m_bMakeRoom = false;
			m_iMrField = -1;
			UI_EnableTextInput( false );
		}

		return uiSoundNull;
	}

	// 快速加入的设置面板：模式 / 地图名 / 最少人员 + 8 个复选框 + 确定 / 取消
	if( m_bQuickJoin && m_iMode == MODE_ROOM )
	{
		if( key == K_BACKSPACE && down && m_iQjField == 0 )
		{
			if( m_szQjMin[0] ) m_szQjMin[strlen( m_szQjMin ) - 1] = 0;
			return uiSoundNull;
		}

		if( key == K_ESCAPE && down )
		{
			m_bQuickJoin = false;
			m_iQjHover = -1;
			m_iQjField = -1;
			UI_EnableTextInput( false );
			return uiSoundNull;
		}

		if( key != K_MOUSE1 || !down )
			return uiSoundNull;

		// 原图按钮：确定 x194..258 / 取消 x270..337，y274..302
		if( uiStatic.cursorX >= QjX( 190 ) && uiStatic.cursorX <= QjX( 262 ) &&
			uiStatic.cursorY >= QjY( 270 ) && uiStatic.cursorY <= QjY( 304 ) )
		{
			QjApplyAndEnter();
			return uiSoundNull;
		}

		if( uiStatic.cursorX >= QjX( 266 ) && uiStatic.cursorX <= QjX( 341 ) &&
			uiStatic.cursorY >= QjY( 270 ) && uiStatic.cursorY <= QjY( 304 ) )
		{
			m_bQuickJoin = false;
			m_iQjHover = -1;
			m_iQjField = -1;
			UI_EnableTextInput( false );
			return uiSoundNull;
		}

		if( QjItemHit( 0 ) )
		{
			m_iQjMode = ( m_iQjMode + 1 ) & 7;
			m_iQjField = -1;
			UI_EnableTextInput( false );
			EngFuncs::PlayLocalSound( uiSoundLaunch );
			return uiSoundNull;
		}

		if( QjItemHit( 1 ) )
		{
			if( m_iQjMapCount > 0 )
				m_iQjMap = ( m_iQjMap + 1 ) % m_iQjMapCount;

			m_iQjField = -1;
			UI_EnableTextInput( false );
			EngFuncs::PlayLocalSound( uiSoundLaunch );
			return uiSoundNull;
		}

		if( QjItemHit( 2 ) )
		{
			m_iQjField = 0;
			UI_EnableTextInput( true );
			EngFuncs::PlayLocalSound( uiSoundLaunch );
			return uiSoundNull;
		}

		bool toggled = false;

		if( QjItemHit( 3 ) ) { m_bQjPlay = !m_bQjPlay; toggled = true; }
		else if( QjItemHit( 4 ) ) { m_bQjWait = !m_bQjWait; toggled = true; }
		else
		{
			for( int i2 = 0; i2 < 6; i2++ )
			{
				if( QjItemHit( 5 + i2 ) ) { m_bQjMd[i2] = !m_bQjMd[i2]; toggled = true; break; }
			}
		}

		if( toggled ) EngFuncs::PlayLocalSound( uiSoundLaunch );

		// 点到面板空白处：收起输入
		m_iQjField = -1;
		UI_EnableTextInput( false );

		return uiSoundNull;
	}

	// 过场弹窗期间不响应点击
	if( m_iMsgNext >= 0 )
		return uiSoundNull;

	// 自绘控件（背包/页签/分区/解除/网格卡片等）Key 返回 uiSoundNull，
	// 框架不会给它们播点击音，这里统一补 BT_CL；
	// back 是 PicButton，框架已经播过，跳过避免双音
	CMenuBaseItem *h = ( key == K_MOUSE1 && !down ) ? HoverItem() : NULL;
	const char *sound = BaseClass::Key( key, down );

	if( h && h != &back )
		EngFuncs::PlayLocalSound( uiSoundLaunch );

	return sound;
}

// 面板里七行的可点区域（设计坐标，面板 240..783 / 153..614）
bool CMenuArmory::MrHitRow( int row ) const
{
	// 触控范围与悬停条一致：房间名 150..391，其余 5 格 150..277
	float rightF = ( row == 0 ) ? 391.0f : 277.0f;

	if( uiStatic.cursorX < MrX( 150.0f / 424.0f ) || uiStatic.cursorX > MrX( rightF / 424.0f ) )
		return false;

	return ( uiStatic.cursorY >= MrY( MrBoxTopF( row ) ) && uiStatic.cursorY <= MrY( MrBoxBotF( row ) ) );
}

bool CMenuArmory::QjItemRect( int item, int &x0, int &y0, int &x1, int &y1 ) const
{
	// 全部是原图 531x338 里的实测像素框；触控与悬停共用这一套
	switch( item )
	{
	case 0:  x0 = 118; y0 = 60;  x1 = 259; y1 = 79;  return true;	// 游戏模式输入框（原图暗条 62..77，含框）
	case 1:  x0 = 118; y0 = 82;  x1 = 259; y1 = 101; return true;	// 地图名输入框（原图暗条 84..99，含框）
	case 2:  x0 = 139; y0 = 229; x1 = 189; y1 = 245; return true;	// 最少人员（含边框）
	case 3:  x0 = 55;  y0 = 170; x1 = 72;  y1 = 187; return true;	// 游戏中
	case 4:  x0 = 55;  y0 = 193; x1 = 72;  y1 = 210; return true;	// 等待中
	case 5:  x0 = 306; y0 = 169; x1 = 324; y1 = 187; return true;	// 普通赛（□ 实测 308,171 14x14）
	case 6:  x0 = 389; y0 = 169; x1 = 407; y1 = 187; return true;	// 爆头战（□ 实测 391,171）
	case 7:  x0 = 306; y0 = 189; x1 = 324; y1 = 207; return true;	// 狙击战（□ 实测 308,191）
	case 8:  x0 = 389; y0 = 189; x1 = 407; y1 = 207; return true;	// 散弹枪战（□ 实测 391,191）
	case 9:  x0 = 306; y0 = 209; x1 = 324; y1 = 227; return true;	// 手枪战（□ 实测 308,211）
	case 10: x0 = 306; y0 = 229; x1 = 324; y1 = 247; return true;	// 刀战（□ 实测 308,231）
	}

	return false;
}

bool CMenuArmory::QjItemHit( int item ) const
{
	int x0, y0, x1, y1;

	if( !QjItemRect( item, x0, y0, x1, y1 ) )
		return false;

	return ( uiStatic.cursorX >= QjX( x0 ) && uiStatic.cursorX <= QjX( x1 ) &&
		uiStatic.cursorY >= QjY( y0 ) && uiStatic.cursorY <= QjY( y1 ) );
}

void CMenuArmory::QjLoadMaps()
{
	m_iQjMapCount = 0;

	EngFuncs::CreateMapsList( TRUE );
	char *afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL );

	if( !afile ) return;

	char token[256];
	char *pfile = EngFuncs::COM_ParseFile( afile, token );

	while( pfile && m_iQjMapCount < 64 )
	{
		if( token[0] && token[0] != '#' )
			Q_strncpy( m_szQjMaps[m_iQjMapCount++], token, 32 );

		pfile = EngFuncs::COM_ParseFile( pfile, token );
	}

	EngFuncs::COM_FreeFile( afile );
	m_iQjMap = 0;
}

void CMenuArmory::DrawQuickJoinValues()
{
	static const char *modes[8] = {
		"Classic", "Deathmatch", "Team Deathmatch", "Biohazard 1",
		"Biohazard 3", "Biohazard Story", "Gun Game", "Zombie Base Builder"
	};

	int fs = (int)( 12 * uiStatic.scaleY );
	char buf[64];

	// 游戏模式（输入框边框 x120..258 / y57..76，文字上下居中）
	int tx = QjX( 128 );
	int tw = QjX( 254 ) - tx;

	UI_DrawString( font, Point( tx, QjY( 63 ) ), Size( tw, fs ),
		modes[m_iQjMode & 7], PackRGBA( 236, 226, 200, 255 ), fs, QM_LEFT, ETF_SHADOW );

	// 地图名
	const char *map = ( m_iQjMapCount > 0 ) ? m_szQjMaps[m_iQjMap % m_iQjMapCount] : "";

	UI_DrawString( font, Point( tx, QjY( 85 ) ), Size( tw, fs ),
		*map ? map : "-", PackRGBA( 236, 226, 200, 255 ), fs, QM_LEFT, ETF_SHADOW );

	// 最少人员：只显示数字，光标跟在数字后（和创建房间面板同一套闪烁）
	if( m_iQjField == 0 && ( uiStatic.realTime & 499 ) < 250 )
		snprintf( buf, sizeof( buf ), "%s_", m_szQjMin );
	else
		snprintf( buf, sizeof( buf ), "%s", m_szQjMin );

	tx = QjX( 144 );
	tw = QjX( 186 ) - tx;

	UI_DrawString( font, Point( tx, QjY( 231 ) ), Size( tw, fs ),
		buf, PackRGBA( 236, 226, 200, 255 ), fs, QM_LEFT, ETF_SHADOW );

	// 8 个复选框：勾上时把 HighFocus_dis.tga（15x14 带白勾）贴进原图的「□」
	if( !m_hQjChk ) m_hQjChk = EngFuncs::PIC_Load( "gfx/shell/armory/HighFocus_dis.tga" );

	if( m_hQjChk )
	{
		// 原图「□」逐格实测：左侧两格 16x16，右侧六格 14x14
		struct QjChk { int x, y, s; bool on; };
		QjChk chk[8] =
		{
			{ 55, 170, 16, m_bQjPlay }, { 55, 193, 16, m_bQjWait },
			{ 308, 171, 14, m_bQjMd[0] }, { 391, 171, 14, m_bQjMd[1] },
			{ 308, 191, 14, m_bQjMd[2] }, { 391, 191, 14, m_bQjMd[3] },
			{ 308, 211, 14, m_bQjMd[4] }, { 308, 231, 14, m_bQjMd[5] },
		};

		EngFuncs::PIC_Set( m_hQjChk, 255, 255, 255, 255 );

		for( int i = 0; i < 8; i++ )
		{
			if( !chk[i].on ) continue;

			EngFuncs::PIC_DrawTrans( Point( QjX( chk[i].x ), QjY( chk[i].y ) ),
				Size( QjX( chk[i].s ) - QjX( 0 ), QjY( chk[i].s ) - QjY( 0 ) ) );
		}
	}
}

void CMenuArmory::QjApplyAndEnter()
{
	static const char *codes[8] = { "none", "dm", "tdm", "zb1", "zb3", "zbs", "gd", "zbb" };
	static const char *modes[8] = {
		"Classic", "Deathmatch", "Team Deathmatch", "Biohazard 1",
		"Biohazard 3", "Biohazard Story", "Gun Game", "Zombie Base Builder"
	};

	m_bQuickJoin = false;
	m_iQjHover = -1;
	m_iQjField = -1;
	UI_EnableTextInput( false );

	g_bRoomHost = false;	// 快速加入 = 普通玩家，按钮为「准备 / 取消准备」

	// 随机进一个频道，再在它的房间表里按当前「游戏模式」挑一间没满的房间
	// （不是加入界面3当前选中的那一行）
	unsigned int seed = uiStatic.realTime + 1u;
	seed = seed * 2654435761u + 0x9E3779B9u;
	if( seed == 0 ) seed = 1;

	m_iChannel = (int)( ( seed >> 8 ) % 13u );
	m_iServerMode = m_iQjMode;

	roomList.Build( m_iChannel, m_iQjMode );

	const char *wantMode = modes[m_iQjMode & 7];
	const char *wantMap = ( m_iQjMapCount > 0 ) ? m_szQjMaps[m_iQjMap % m_iQjMapCount] : "";
	int pick = -1, pickMap = -1, pickAny = -1;

	for( int i = 0; i < roomList.m_iCount; i++ )
	{
		CRoomList::Room r = roomList.At( i );
		if( r.cur >= r.cap && r.status == 1 ) continue;	// 满员又在游戏中的不加入

		if( pickAny < 0 ) pickAny = i;

		if( r.mode && !strcasecmp( r.mode, wantMode ) )
		{
			if( pick < 0 ) pick = i;
			if( pickMap < 0 && wantMap[0] && r.map && !strcasecmp( r.map, wantMap ) )
				pickMap = i;
		}
	}

	if( pickMap >= 0 ) pick = pickMap;		// 地图也对上的优先
	if( pick < 0 ) pick = pickAny;			// 同模式全满：退而求其次，进任意没满的
	if( pick < 0 ) pick = 0;

	roomList.m_iSel = pick;

	CRoomList::Room jr = roomList.At( pick );
	Q_strncpy( g_szCrName, ( jr.name && jr.name[0] ) ? jr.name : "CF ROOM", sizeof( g_szCrName ) );
	Q_strncpy( g_szCrMode, ( jr.mode && jr.mode[0] ) ? jr.mode : wantMode, sizeof( g_szCrMode ) );
	Q_strncpy( g_szCrCode, CRoomList::CodeOf( jr.mode ), sizeof( g_szCrCode ) );
	Q_strncpy( g_szCrMap, ( jr.map && jr.map[0] ) ? jr.map : "", sizeof( g_szCrMap ) );

	// 先弹提示窗口，再进房间内（和界面1/2 的连接过场同一套）
	EngFuncs::CvarSetString( "mp_gamemode", g_szCrCode );
	leftTab.m_bCharTab = false;
	BeginTransition( MODE_GAMEROOM );
}

void CMenuArmory::DrawMakeRoomValues()
{
	static const char *modes[8] = {
		"Classic", "Deathmatch", "Team Deathmatch", "Biohazard 1",
		"Biohazard 3", "Biohazard Story", "Gun Game", "Zombie Base Builder"
	};

	int fs = (int)( 12 * uiStatic.scaleY );
	int x = MrX( 156.0f / 424.0f );
	int w = MrX( 386.0f / 424.0f ) - x;
	char buf[64];

	for( int row = 0; row < 7; row++ )
	{
		const char *text = NULL;
		char tmp[64];

		switch( row )
		{
		case 0:
			Q_strncpy( tmp, m_szMrName, sizeof( tmp ) );
			if( m_iMrField == 0 && ( uiStatic.realTime & 499 ) < 250 )
			{
				int n = (int)strlen( tmp );
				if( n < 20 ) { tmp[n] = '_'; tmp[n + 1] = 0; }
			}
			text = tmp;
			break;
		case 1: text = modes[m_iMrMode & 7]; break;
		case 2: text = m_iMrRule ? "TIME LIMIT" : "WIN LIMIT"; break;
		case 3: snprintf( tmp, sizeof( tmp ), "%d ROUNDS", m_iMrTarget ); text = tmp; break;
		case 4:
			// 旧界面 BOT Quota：只显示数字，光标跟在数字后
			if( m_iMrField == 2 && ( uiStatic.realTime & 499 ) < 250 )
				snprintf( tmp, sizeof( tmp ), "%s_", m_szMrPlr );
			else
				snprintf( tmp, sizeof( tmp ), "%s", m_szMrPlr );
			text = tmp;
			break;
		case 5:
			// 观战模式：图片上已有「□ 开启」，「□」处画一个绿色勾
			if( m_bMrSpec )
			{
				// 开启时用 HighFocus_dis.tga（15x14，带白勾）盖在「□」上
				if( !m_hMrChk ) m_hMrChk = EngFuncs::PIC_Load( "gfx/shell/armory/HighFocus_dis.tga" );

				if( m_hMrChk )
				{
					EngFuncs::PIC_Set( m_hMrChk, 255, 255, 255, 255 );
					// 正好盖住原图「□」：实测 x150..162 / y231..242
					EngFuncs::PIC_DrawTrans( Point( MrX( 150.0f / 424.0f ), MrY( 231.0f / 360.0f ) ),
						Size( MrW( 12.0f / 424.0f ), MrH( 11.0f / 360.0f ) ) );
				}
			}
			continue;
		case 6:
		{
			int n = (int)strlen( m_szMrPass );
			if( n > 16 ) n = 16;

			for( int i = 0; i < n; i++ ) tmp[i] = '*';
			tmp[n] = 0;

			// 正在输入：与旧界面 CMenuField 一致的光标闪烁（半周期亮）
			if( m_iMrField == 3 && n < 16 && ( uiStatic.realTime & 499 ) < 250 )
			{
				tmp[n] = '_';
				tmp[n + 1] = 0;
			}

			text = tmp;
			break;
		}
		}

		if( !text ) continue;

		UI_DrawString( font, Point( x, MrRowY( row ) - fs / 2 ),
			Size( w, fs ), text, PackRGBA( 236, 226, 200, 255 ), fs, QM_LEFT,
			ETF_SHADOW | ETF_NOSIZELIMIT );

	}
}


// 确定：把面板设定写进全局，再以房主身份进房间
void CMenuArmory::MrApplyAndEnter()
{
	static const char *codes[8] = { "none", "dm", "tdm", "zb1", "zb3", "zbs", "gd", "zbb" };
	static const char *modes[8] = {
		"Classic", "Deathmatch", "Team Deathmatch", "Biohazard 1",
		"Biohazard 3", "Biohazard Story", "Gun Game", "Zombie Base Builder"
	};

	m_bMakeRoom = false;
		m_iMrField = -1;
	m_iMrHover = -1;
	UI_EnableTextInput( false );

	g_bCreatedRoom = true;
	g_bRoomHost = true;

	Q_strncpy( g_szCrName, m_szMrName[0] ? m_szMrName : "CF ROOM", sizeof( g_szCrName ) );
	Q_strncpy( g_szCrMode, modes[m_iMrMode & 7], sizeof( g_szCrMode ) );
	Q_strncpy( g_szCrCode, codes[m_iMrMode & 7], sizeof( g_szCrCode ) );
	Q_strncpy( g_szCrPass, m_szMrPass, sizeof( g_szCrPass ) );
	g_iCrBots = atoi( m_szMrPlr );
	if( g_iCrBots > 32 ) g_iCrBots = 32;
	g_iCrPlayers = 32;
	g_iCrRule = m_iMrRule;
	g_iCrTarget = m_iMrTarget;
	g_bCrSpectate = m_bMrSpec;

	// 地图沿用房间里选中的那张；没有选中就用 maps.lst 第一张
	CRoomList::Room r = roomList.At( roomList.m_iSel );
	Q_strncpy( g_szCrMap, ( roomList.m_iCount > 0 && r.map ) ? r.map : "", sizeof( g_szCrMap ) );

	if( !g_szCrMap[0] )
	{
		EngFuncs::CreateMapsList( TRUE );
		char *afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL );

		if( afile )
		{
			char token[256];
			char *pfile = EngFuncs::COM_ParseFile( afile, token );

			if( pfile ) Q_strncpy( g_szCrMap, token, sizeof( g_szCrMap ) );
			EngFuncs::COM_FreeFile( afile );
		}
	}

	RoomEnterGameRoom();
}

void CMenuArmory::Char( int key )
{
	BaseClass::Char( key );

	if( key < 32 || key > 126 )
		return;

	// 快速加入面板的「最少人员」：只收数字，最多 2 位
	if( m_bQuickJoin && m_iQjField == 0 )
	{
		if( key >= '0' && key <= '9' )
		{
			int n = (int)strlen( m_szQjMin );

			if( n == 1 && m_szQjMin[0] == '0' ) n = 0;

			if( n < 2 )
			{
				m_szQjMin[n] = (char)key;
				m_szQjMin[n + 1] = 0;
			}

			if( atoi( m_szQjMin ) > 32 ) Q_strncpy( m_szQjMin, "32", sizeof( m_szQjMin ) );
			if( atoi( m_szQjMin ) == 0 ) m_szQjMin[0] = 0;
		}

		return;
	}

	if( !m_bMakeRoom || m_iMrField < 0 )
		return;

	if( key < 32 || key > 126 )
		return;

	switch( m_iMrField )
	{
	case 0:		// 房间名
		if( strlen( m_szMrName ) < 20 )
		{
			int n = (int)strlen( m_szMrName );
			m_szMrName[n] = (char)key;
			m_szMrName[n + 1] = 0;
		}
		break;
	case 1:		// 胜利目标（只收数字）
		if( key >= '0' && key <= '9' )
			m_iMrTarget = ( m_iMrTarget % 10 ) * 10 + ( key - '0' );
		if( m_iMrTarget < 1 ) m_iMrTarget = 1;
		if( m_iMrTarget > 30 ) m_iMrTarget = 30;
		break;
	case 3:		// 密码（和旧界面一样：最多 16 位、显示为星号）
		if( strlen( m_szMrPass ) < 16 )
		{
			int n = (int)strlen( m_szMrPass );
			m_szMrPass[n] = (char)key;
			m_szMrPass[n + 1] = 0;
		}
		break;
	case 2:		// BOT 数量（旧界面 BOT Quota：只收数字，0 视作空，上限 32）
		if( key >= '0' && key <= '9' )
		{
			int n = (int)strlen( m_szMrPlr );

			if( n == 1 && m_szMrPlr[0] == '0' ) n = 0;	// 前导 0 直接替换

			if( n < 3 )
			{
				m_szMrPlr[n] = (char)key;
				m_szMrPlr[n + 1] = 0;
			}

			if( atoi( m_szMrPlr ) > 32 )
				Q_strncpy( m_szMrPlr, "32", sizeof( m_szMrPlr ) );
			if( atoi( m_szMrPlr ) == 0 )
				m_szMrPlr[0] = 0;
		}
		break;

	}
}

// 大厅 BGM：同一首不重头播，换页面才切
static void ArmoryBgmSet( const char *track )
{
	static char s_szCur[64] = "";

	if( !track ) track = "";

	if( !stricmp( s_szCur, track ) )
		return;

	Q_strncpy( s_szCur, track, sizeof( s_szCur ) );

	if( track[0] )
		EngFuncs::PlayBackgroundTrack( track, track );
	else
		EngFuncs::PlayBackgroundTrack( NULL, NULL );
}

// 各界面用哪首：服务器/频道/房间列表 = track1，房间内（建房或进别人的房）= track2，
// 超值礼包/游戏商城/积分商城 = track4，个人仓库 = track3
void CMenuArmory::UpdateBgm( void )
{
	const char *track = NULL;

	if( m_iMode == MODE_GRID && m_iStub == 0 )
		track = "bgm_track3_loop";
	else if( m_iStub == 1 || m_iStub == 3 || m_iStub == 4 )
		track = "bgm_track4_loop";
	else if( m_iMode == MODE_GAMEROOM )
		track = "bgm_track2_loop";	// 建好房/进别人的房：加载房间后播
	else if( m_iMode == MODE_SERVER || m_iMode == MODE_CHANNEL || m_iMode == MODE_ROOM )
		track = "bgm_track1_loop";

	ArmoryBgmSet( track );
}

void CMenuArmory::Draw()
{
	UpdateBgm();

	// 从服务器/频道/房间页切回仓库时，首帧图标常还没加载出来（要切一下背包才出现），
	// 这里延后两帧自动再刷一次，效果等同于手动切背包
	if( m_iDirtyRefresh > 0 && m_iMode == MODE_GRID )
	{
		if( --m_iDirtyRefresh == 0 )
		{
			Refresh();
			view.ResetScroll();
		}
	}

	g_bModalPanel = ( m_bMakeRoom || m_bQuickJoin ) && m_iMode == MODE_ROOM;

	HoverArmUpdate();

	BaseClass::Draw();

	// 保卫者 / 潜伏者 两张牌：没选过阵营就一张都不画，选了之后才出现
	{
		const char *selChar = EngFuncs::GetCvarString( "cl_character" );
		if( m_iMode != MODE_GRID || m_iSection != 1 || !selChar || !selChar[0] )
			goto skipSideChips;
	}
	{
		static HIMAGE hGRD = 0, hGRF = 0, hBLD = 0, hBLF = 0;

		if( !hGRD ) hGRD = EngFuncs::PIC_Load( "gfx/shell/armory/UniGRDown.tga" );
		if( !hGRF ) hGRF = EngFuncs::PIC_Load( "gfx/shell/armory/UniGRFocus.tga" );
		if( !hBLD ) hBLD = EngFuncs::PIC_Load( "gfx/shell/armory/UniBLDown.tga" );
		if( !hBLF ) hBLF = EngFuncs::PIC_Load( "gfx/shell/armory/UniBLFocus.tga" );

		static int lastCX = -9999, lastCY = -9999;
		bool moved = ( uiStatic.cursorX != lastCX || uiStatic.cursorY != lastCY );

		for( int i = 0; i < 2; i++ )
		{
			// 参考图实测：两张同宽同高、左缘对齐、上下紧贴
			// 像素 90..212 / 597..664 换算成虚拟 33..78 / 355..376
			int vx = 33;
			int vy = ( i == 0 ) ? 354 : 376;
			int vw = 45;
			int vh = 22;
			int px = (int)( vx * uiStatic.scaleX );
			int py = (int)( vy * uiStatic.scaleY );
			int pw = (int)( vw * uiStatic.scaleX );
			int ph = (int)( vh * uiStatic.scaleY );

			// 只有指针真的在动才认悬停：手机点一下手指不动，就不会卡在 Focus
			bool inside = ( uiStatic.cursorX >= px && uiStatic.cursorX < px + pw &&
				uiStatic.cursorY >= py && uiStatic.cursorY < py + ph );

			bool active = ( i == 1 ) == m_bPreviewSide;

			// 另一张不要求“指针在动”，手指停上去就出 Focus；当前那张还是只在拖动时出 Focus
			bool hot = inside && ( moved || !active ) && m_iChipHoverSuppress <= 0;

			// 当前阵营那张常显 Down；另一张平时不画，只有指针停上去才出它的 Focus
			if( !active && !hot )
				continue;

			HIMAGE img = ( i == 0 ) ? ( hot ? hGRF : hGRD ) : ( hot ? hBLF : hBLD );

			if( img )
			{
				EngFuncs::PIC_Set( img, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( px, py ), Size( pw, ph ) );
			}
		}

		lastCX = uiStatic.cursorX;
		lastCY = uiStatic.cursorY;

		if( m_iChipHoverSuppress > 0 )
			m_iChipHoverSuppress--;
	}

skipSideChips:;

	// 左上角那条横条：服务器/频道/房间/房间内四个界面用同一位置、同一字号显示
	if( m_iMode == MODE_SERVER || m_iMode == MODE_CHANNEL ||
		m_iMode == MODE_ROOM || m_iMode == MODE_GAMEROOM )
	{
		char szName[32] = { 0 };
		char szLoc[96] = { 0 };

		// 服务器名称（界面1 那一格的名字，如 "ZombieBaseBuilder 6"）
		if( m_szServerName[0] )
			Q_strncpy( szName, m_szServerName, sizeof( szName ) );

		snprintf( szLoc, sizeof( szLoc ), "%s", szName );

		// 频道：选中频道之后才出现（界面1 只显示服务器名）
		bool bChan = ( m_iMode == MODE_CHANNEL ) ? ( channelList.m_iSel >= 0 )
			: ( m_iMode == MODE_ROOM || m_iMode == MODE_GAMEROOM );

		if( bChan )
		{
			size_t len = strlen( szLoc );
			snprintf( szLoc + len, sizeof( szLoc ) - len, "%sChannel %d", szLoc[0] ? "-" : "", m_iChannel + 1 );
		}

		// 房号：房间页点过某一行、房间内页才算进入；自己建的房写 HOST
		if( m_iMode == MODE_GAMEROOM && g_bCreatedRoom )
		{
			size_t len = strlen( szLoc );
			snprintf( szLoc + len, sizeof( szLoc ) - len, "%sHOST", szLoc[0] ? "-" : "" );
		}
		else if( m_iMode == MODE_GAMEROOM || ( m_iMode == MODE_ROOM && roomList.m_bPicked ) )
		{
			size_t len = strlen( szLoc );
			int rn = ( roomList.m_iCount > 0 ) ? roomList.At( roomList.m_iSel ).num : 0;
			snprintf( szLoc + len, sizeof( szLoc ) - len, "%s%d", szLoc[0] ? "-" : "", rn );
		}

		// 位置四界面固定：左边距 26、横条内层 y=100 高 24、垂直居中
		int lx = (int)( 26 * uiStatic.scaleX );
		int lw = (int)( 265 * uiStatic.scaleX );
		int maxH = (int)( 24 * uiStatic.scaleY );

		// 字号尽量大（16 号起），放不下才降一档，并优先保住完整的「频道 n」写法
		char szFull[96] = { 0 }, szAbbr[96] = { 0 };
		const char *namePart = szName;
		int roomNum = 0;

		if( m_iMode == MODE_GAMEROOM && g_bCreatedRoom )
			roomNum = -1;		// -1 表示 HOST
		else if( m_iMode == MODE_GAMEROOM || ( m_iMode == MODE_ROOM && roomList.m_bPicked ) )
			roomNum = ( roomList.m_iCount > 0 ) ? roomList.At( roomList.m_iSel ).num : 0;

		int fs = (int)( 16 * uiStatic.scaleY );
		int lfs = fs;
		const char *draw = szLoc;

		for( ; fs >= (int)( 11 * uiStatic.scaleY ); fs-- )
		{
			// 完整写法：服务器名-频道 n-房号
			if( bChan )
			{
				if( roomNum > 0 )
					snprintf( szFull, sizeof( szFull ), "%s-Channel %d-%d", namePart, m_iChannel + 1, roomNum );
				else if( roomNum < 0 )
					snprintf( szFull, sizeof( szFull ), "%s-Channel %d-Host", namePart, m_iChannel + 1 );
				else
					snprintf( szFull, sizeof( szFull ), "%s-Channel %d", namePart, m_iChannel + 1 );

				if( roomNum > 0 )
					snprintf( szAbbr, sizeof( szAbbr ), "%s-CH %d-%d", namePart, m_iChannel + 1, roomNum );
				else if( roomNum < 0 )
					snprintf( szAbbr, sizeof( szAbbr ), "%s-CH %d-HOST", namePart, m_iChannel + 1 );
				else
					snprintf( szAbbr, sizeof( szAbbr ), "%s-CH %d", namePart, m_iChannel + 1 );
			}
			else
			{
				snprintf( szFull, sizeof( szFull ), "%s", namePart );
				snprintf( szAbbr, sizeof( szAbbr ), "%s", namePart );
			}

			// 按真实字宽量（随字高线性缩放）
			int wFull = 0, wAbbr = 0;
			for( const char *q = szFull; q && *q; q++ )
				wFull += g_FontMgr.GetCharacterWidthScaled( font, (unsigned char)*q, fs );
			for( const char *q = szAbbr; q && *q; q++ )
				wAbbr += g_FontMgr.GetCharacterWidthScaled( font, (unsigned char)*q, fs );

			if( wFull <= lw ) { draw = szFull; lfs = fs; break; }
			if( wAbbr <= lw ) { draw = szAbbr; lfs = fs; break; }

			if( fs <= (int)( 11 * uiStatic.scaleY ) )
			{
				draw = szAbbr;
				lfs = fs;
				break;
			}
		}

		int ly = (int)( 100 * uiStatic.scaleY ) + ( maxH - lfs ) / 2;

		UI_DrawString( font, Point( lx, ly ), Size( lw, lfs ), draw,
			PackRGBA( 222, 230, 240, 255 ), lfs, QM_LEFT, ETF_SHADOW | ETF_NOSIZELIMIT );
	}

	// 光标接触到某个面板按钮时播 BT_H（悬停音），同一按钮不重复播；
	// 武器网格/背包卡片细分到每一格，换格就重新播
	// 房间页：左侧「地图名 / 游戏模式」跟随当前选中行，和表格同一份数据
	if( m_iMode == MODE_GAMEROOM && g_bCreatedRoom )
	{
		gameRoom.SetRoom( g_szCrName, 0, g_szCrMap, g_szCrMode, g_iCrBots + 1, g_iCrPlayers );
	}
	else if( m_iMode == MODE_GAMEROOM && roomList.m_iCount > 0 )
	{
		// 第四界面沿用界面3同一行数据，人数继续实时刷新
		roomList.TickLive();
		CRoomList::Room r = roomList.At( roomList.m_iSel );
		// r.cur 是列表里显示的「已有多少人」，我进去后要再加一个自己
		gameRoom.SetRoom( r.name, r.num, r.map, r.mode, r.cur + 1, r.cap );
	}

	if( m_iMode == MODE_ROOM && roomList.m_iCount > 0 )
	{
		CRoomList::Room r = roomList.At( roomList.m_iSel );
		roomInfo.SetInfo( r.map, r.mode, "5 ROUNDS", "DELTA88" );
	}

	CMenuBaseItem *h = HoverItem();
	int sub = -1;
	if( h == &view )
		sub = view.HitCell( uiStatic.cursorX, uiStatic.cursorY );
	else if( h == &cards )
		sub = cards.HitCard( uiStatic.cursorX, uiStatic.cursorY );
	else if( h == &serverMode )
	{
		int r = -1, c = -1;
		sub = serverMode.Hit( uiStatic.cursorX, uiStatic.cursorY, r, c ) ? ( r * 2 + c ) : -1;
	}
	else if( h == &channelList )
	{
		int r = -1;
		sub = channelList.Hit( uiStatic.cursorX, uiStatic.cursorY, r ) ? r : -1;
	}
	else if( h == &roomList )
	{
		int r = -1;
		sub = roomList.Hit( uiStatic.cursorX, uiStatic.cursorY, r ) ? r : -1;
	}

	if( h != m_pHoverSnd || sub != m_iHoverSub )
	{
		m_pHoverSnd = h;
		m_iHoverSub = sub;

		bool gridLike = ( h == &view || h == &cards || h == &serverMode || h == &channelList );

		// 已经是当前页的 GNB 按钮（个人仓库/礼包/商城/积分）：不播悬停音
		bool quiet = false;
		for( int i = 0; i < 4; i++ )
		{
			if( h == &gnb[i] && gnb[i].m_bNoHoverSound )
			{
				quiet = true;
				break;
			}
		}

		if( h && !quiet && ( !gridLike || sub >= 0 ) )
			EngFuncs::PlayLocalSound( uiSoundRollOver );
	}

	// 创建房间的「房间设置」面板（盖在界面3上）
	if( m_bMakeRoom && m_iMode == MODE_ROOM )
	{
		if( !m_hMrBg ) m_hMrBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_Channel/MakeroomBG.tga" );

		if( m_hMrBg )
		{
			if( !m_hMrDim ) m_hMrDim = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/BlackBG.tga" );

			if( m_hMrDim )
			{
				EngFuncs::PIC_Set( m_hMrDim, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
			}

			// 面板内逐格悬停：除观战模式外都出 ListEffect（房间名照旧）
			int hov = -1;

			if( g_bHoverArmed )
			{
				for( int r = 0; r < 7; r++ )
				{
					if( r == 5 ) continue;
					if( MrHitRow( r ) ) { hov = r; break; }
				}
			}

			if( hov != m_iMrHover )
			{
				m_iMrHover = hov;
				if( hov >= 0 ) EngFuncs::PlayLocalSound( uiSoundRollOver );
			}

			// 424x360 原图按 1.28 铺成 543x461，居中在 (240,153)
			EngFuncs::PIC_Set( m_hMrBg, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( sQjX( 240 ), sQjY( 153 ) ),
				Size( sQjW( 543 ), sQjH( 461 ) ) );

			if( m_iMrHover >= 0 )
			{
				// ListEffect.tga 是 509x22 的横条：按原比例放进这一格，上下居中
				// 高度沿用整格高度；宽度：房间名保持原宽，其余 5 格比之前宽一点
				// 其余 5 格：左端贴格子左边（150），右端到 x277（按标注的两条红线）
				float exF = 150.0f, ewF = 127.0f;

				if( m_iMrHover == 0 )
				{
					exF = 150.0f; ewF = 241.0f;
				}

				int ex = MrX( exF / 424.0f );
				int ew = MrW( ewF / 424.0f );

				int top = MrY( MrBoxTopF( m_iMrHover ) );
				int bot = MrY( MrBoxBotF( m_iMrHover ) );

				CServerMode::DrawListEffect( ex, top, ew, bot - top, 140 );
			}

			DrawMakeRoomValues();
		}

	}

	// 快速加入的设置面板（盖在界面3上）：原图 531x338 按 1:1 摆在 (246,215)
	if( m_bQuickJoin && m_iMode == MODE_ROOM )
	{
		if( !m_hQjBg ) m_hQjBg = EngFuncs::PIC_Load( "gfx/shell/armory/UI_QuickJoin/QuickJoinSettingBG.tga" );

		if( m_hQjBg )
		{
			if( !m_hQjDim ) m_hQjDim = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/BlackBG.tga" );

			if( m_hQjDim )
			{
				EngFuncs::PIC_Set( m_hQjDim, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
			}

			// 悬停：三行输入框 + 8 个复选框，触控用的是同一套框
			int hov = -1;

			if( g_bHoverArmed )
			{
				for( int it = 0; it < 11; it++ )
				{
					if( QjItemHit( it ) ) { hov = it; break; }
				}
			}

			if( hov != m_iQjHover )
			{
				m_iQjHover = hov;
				if( hov >= 0 ) EngFuncs::PlayLocalSound( uiSoundRollOver );
			}

			EngFuncs::PIC_Set( m_hQjBg, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( QjX( 0 ), QjY( 0 ) ),
				Size( sQjW( 531 ), sQjH( 338 ) ) );

			// 三行输入框的悬停条（和创建房间面板同一套 ListEffect）
			if( m_iQjHover >= 0 && m_iQjHover <= 2 )
			{
				int x0 = QjX( 118 ), x1 = QjX( 259 );
				int y0, y1;

				if( m_iQjHover == 0 ) { y0 = QjY( 61 ); y1 = QjY( 79 ); }
				else if( m_iQjHover == 1 ) { y0 = QjY( 83 ); y1 = QjY( 101 ); }
				else { x0 = QjX( 139 ); x1 = QjX( 190 ); y0 = QjY( 229 ); y1 = QjY( 246 ); }

				CServerMode::DrawListEffect( x0, y0, x1 - x0, y1 - y0, 140 );
			}

			DrawQuickJoinValues();
		}
	}

	// UI_MSG 弹窗：界面1/界面2 选中后的连接过场；频道 100% 满时改弹「服务器已满」提示（要按 OK 关掉）
	if( m_iMsgNext >= 0 || m_iMsgNext == -2 )
	{
		unsigned int now = uiStatic.realTime;

		if( !m_hMsgDim ) m_hMsgDim = EngFuncs::PIC_Load( "gfx/shell/armory/UI_GNB/BlackBG.tga" );
		if( !m_hMsgWnd ) m_hMsgWnd = EngFuncs::PIC_Load( "gfx/shell/armory/UI_MSG/MsgWnd.tga" );

		// 半透明黑底（UI_MSG.ini 的 BG 层 0,0,1024,768）
		if( m_hMsgDim )
		{
			EngFuncs::PIC_Set( m_hMsgDim, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( 0, 0 ), Size( ScreenWidth, ScreenHeight ) );
		}

		// 对话框：UI_MSG.ini MSG_BG = 252|201|520|366（1024x768 设计坐标）
		if( m_hMsgWnd )
		{
			EngFuncs::PIC_Set( m_hMsgWnd, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( Point( (int)( 252 * uiStatic.scaleX ), (int)( 201 * uiStatic.scaleY ) ),
				Size( (int)( 520 * uiStatic.scaleX ), (int)( 366 * uiStatic.scaleY ) ) );
		}

		int fs = (int)( 15 * uiStatic.scaleY );
		int tx = (int)( 280 * uiStatic.scaleX );
		int tw = (int)( 464 * uiStatic.scaleX );

		if( m_iMsgNext == -2 )
		{
			// 满员：等有人退出频道，按 OK 返回频道列表
			UI_DrawString( font, Point( tx, (int)( 398 * uiStatic.scaleY ) ), Size( tw, fs ), "Server is full.",
				PackRGBA( 255, 255, 255, 255 ), fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

			UI_DrawString( font, Point( tx, (int)( 422 * uiStatic.scaleY ) ), Size( tw, fs ), "Please wait for a player to leave",
				PackRGBA( 255, 255, 255, 255 ), fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

			// OK 按钮：UI_MSG.ini EXIT2 = 475|504|74|31
			int ox = (int)( 475 * uiStatic.scaleX );
			int oy = (int)( 504 * uiStatic.scaleY );
			int ow = (int)( 74 * uiStatic.scaleX );
			int oh = (int)( 31 * uiStatic.scaleY );

			bool hot = ( uiStatic.cursorX >= ox && uiStatic.cursorX <= ox + ow &&
				uiStatic.cursorY >= oy && uiStatic.cursorY <= oy + oh );

			const char *okPath = m_iMsgPressOk ? "gfx/shell/armory/UI_GNB/OKDown.tga"
				: ( hot ? "gfx/shell/armory/UI_GNB/OKfocus.tga" : "gfx/shell/armory/UI_GNB/OKup.tga" );

			HIMAGE hOk = EngFuncs::PIC_Load( okPath );

			if( hOk )
			{
				EngFuncs::PIC_Set( hOk, 255, 255, 255, 255 );
				EngFuncs::PIC_DrawTrans( Point( ox, oy ), Size( ow, oh ) );
			}
		}
		else if( now - m_iMsgStart >= m_iMsgDur )
		{
			int next = m_iMsgNext;
			m_iMsgNext = -1;

			if( m_bStartGameAfterMsg )
			{
				m_bStartGameAfterMsg = false;

				ArmoryStartGameHide();
				StartGameFromRoom( m_szStartMap, m_iStartBots );
			}
			else if( m_bEnterRoomAfterMsg )
			{
				m_bEnterRoomAfterMsg = false;
				RoomEnterGameRoom();
			}
			else
				SetMode( next, 0 );
		}
		else
		{
			// 提示文字：界面1=连服务器，界面2=连频道
			// 对应 ini 文案「正在连接服务器/频道。请稍等。」
			const char *line1 = ( m_bStartGameAfterMsg ) ? "Starting game, please wait." :
				( m_bEnterRoomAfterMsg ) ? "Entering room, please wait." :
				( ( m_iMsgNext == MODE_ROOM ) ? "Connecting to channel..." :
				( ( m_iMsgNext == MODE_GAMEROOM ) ? "Connecting to room..." : "Connecting to server..." ) );

			UI_DrawString( font, Point( tx, (int)( 398 * uiStatic.scaleY ) ), Size( tw, fs ), line1,
				PackRGBA( 255, 255, 255, 255 ), fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );

			if( !m_bEnterRoomAfterMsg && !m_bStartGameAfterMsg )
				UI_DrawString( font, Point( tx, (int)( 422 * uiStatic.scaleY ) ), Size( tw, fs ), "Please wait.",
					PackRGBA( 255, 255, 255, 255 ), fs, QM_CENTER, ETF_SHADOW | ETF_NOSIZELIMIT );
		}
	}

	// 进度在 CIntroHint::Draw 里推进，满 100% 后等这一帧画完再切到仓库
	if( m_iMode == MODE_INTRO && g_bIntroTimeUp )
		IntroDone();
}

void CMenuArmory::IntroDone()
{
	introArt.Hide();
	introHint.Hide();

	// 加载走满后进入 ui_Server 服务器列表界面
	SetMode( MODE_SERVER );
}

void CMenuArmory::BeginTransition( int nextMode, unsigned int ms )
{
	m_iMsgDur = ( ms > 0 ) ? ms : 900;
	m_iMsgNext = nextMode;
	m_iMsgStart = uiStatic.realTime;

	EngFuncs::PlayLocalSound( uiSoundLaunch );
}

void CMenuArmory::SetMode( int mode, int cat )
{
	m_iMode = mode;
	m_iStub = 0;

	// 换界面前先关掉悬停高亮，等光标真的动了再亮
	HoverArmReset();

	// BGM 由 UpdateBgm() 按当前界面统一挑，这里不直接播

	if( mode == MODE_INTRO )
	{
		// 加载过场：随机挑一张 LobbyHome 的 CF 启动图，底部走百分比，
		// 100% 后进入 ui_Server 服务器列表界面
		introArt.SetArt( g_szLobbyArt[EngFuncs::RandomLong( 0, LOBBY_ART_COUNT - 1 )] );
		introArt.Show();
		introHint.Show();

		// 开始计时，进度条走满自动切换，不需要点击
		g_iIntroStart = uiStatic.realTime;
		g_bIntroTimeUp = false;
		return;
	}

	introArt.Hide();
	introHint.Hide();

	// 除 ui_Server 页外，服务器界面全部隐藏
	serverPanel.Hide();
	serverEnter.Hide();
	serverRep.Hide();
	serverExit.Hide();
	serverMode.Hide();

	channelPanel.Hide();
	channelList.Hide();
	channelEnter.Hide();
	channelRep.Hide();

	roomPanel.Hide();
	roomList.Hide();
	roomInfo.Hide();
	roomEnter.Hide();
	roomMake.Hide();
	roomMission.Hide();
	roomTutorial.Hide();
	roomQuick.Hide();
	roomQuickSet.Hide();

	gameRoom.Hide();


	if( mode == MODE_SERVER )
	{
		// ui_Server 服务器列表界面：铺满全屏，只留进入/刷新/关闭
		serverPanel.Show();
		serverEnter.Show();
		serverRep.Show();
		serverExit.Show();

		serverMode.Show();

		// 仓库相关控件全部收起
		view.Hide();
		cards.Hide();
		sectionBar.Hide();
		equipped.Hide();
		stub.Hide();
		leftTab.Hide();
		charBg.Hide();

		tabPri.Hide(); tabSec.Hide(); tabKni.Hide(); tabGrn.Hide();
		viewHint.Hide();

		// 右上 4 图标属于仓库主页，服务器页只保留右上角的关闭（交叉）按钮
		for( int i = 0; i < 4; i++ )
			topIcon[i].Hide();

		for( int i = 0; i < 7; i++ )
		{
			bag[i].Hide();
			uneq[i].Hide();
		}

		UpdateGnb();
		return;
	}

	if( mode == MODE_CHANNEL )
	{
		// ui_Channel 频道列表页：全屏频道底图 + 频道列表 + 刷新/进入频道 + 关闭
		channelPanel.Show();
		channelList.Randomize();
		channelList.m_iSel = -1;
		channelList.Show();
		channelEnter.Show();
		channelRep.Show();

		// 频道页补回右上 4 个图标（返回 / 好友 / 设置 / 交叉）
		for( int i = 0; i < 4; i++ )
			topIcon[i].Show();

		view.Hide();
		cards.Hide();
		sectionBar.Hide();
		equipped.Hide();
		stub.Hide();
		leftTab.Hide();
		charBg.Hide();

		tabPri.Hide(); tabSec.Hide(); tabKni.Hide(); tabGrn.Hide();
		viewHint.Hide();

		for( int i = 0; i < 7; i++ )
		{
			bag[i].Hide();
			uneq[i].Hide();
		}

		UpdateGnb();
		return;
	}

	if( mode == MODE_ROOM )
	{
		// ui_RoomList 房间列表页：全屏 LobbyBG + 左侧房间信息 + 6 栏房间表 + 底部按钮
		roomPanel.Show();
		roomList.Build( m_iChannel, m_iServerMode );	// 频道定数量、界面1的模式定房间为主
		roomList.Show();
		roomInfo.Show();
		roomEnter.Show();
		roomMake.Show();
		roomMission.Show();
		roomTutorial.Show();
		roomQuick.Show();
		roomQuickSet.Show();

		CRoomList::Room r = roomList.At( roomList.m_iSel );
		char szTarget[24];
		snprintf( szTarget, sizeof( szTarget ), "%d ROUNDS", 5 );
		roomInfo.SetInfo( r.map, r.mode, szTarget, "DELTA88" );

		for( int i = 0; i < 4; i++ )
			topIcon[i].Show();

		view.Hide();
		cards.Hide();
		sectionBar.Hide();
		equipped.Hide();
		stub.Hide();
		leftTab.Hide();
		charBg.Hide();

		tabPri.Hide(); tabSec.Hide(); tabKni.Hide(); tabGrn.Hide();
		viewHint.Hide();

		for( int i = 0; i < 7; i++ )
		{
			bag[i].Hide();
			uneq[i].Hide();
		}

		UpdateGnb();
		return;
	}

	if( mode == MODE_GAMEROOM )
	{
		// 第四界面：使用 RoomBG 底图 + BagBG 行板 + 背包数字槽位 + UI_Chat 聊天栏 + UI_Channel 按钮
		if( g_bCreatedRoom )
			gameRoom.SetRoom( g_szCrName, 0, g_szCrMap, g_szCrMode, g_iCrBots + 1, g_iCrPlayers );
		else
		{
			CRoomList::Room r = roomList.At( roomList.m_iSel );
			// r.cur 是列表里显示的「已有多少人」，我进去后要再加一个自己
		gameRoom.SetRoom( r.name, r.num, r.map, r.mode, r.cur + 1, r.cap );
			gameRoom.m_iStatus = r.status;
		}
		gameRoom.Show();

		for( int i = 0; i < 4; i++ )
			topIcon[i].Show();

		view.Hide();
		cards.Hide();
		sectionBar.Hide();
		equipped.Hide();
		stub.Hide();
		leftTab.Hide();
		charBg.Hide();

		tabPri.Hide(); tabSec.Hide(); tabKni.Hide(); tabGrn.Hide();
		viewHint.Hide();

		for( int i = 0; i < 7; i++ )
		{
			bag[i].Hide();
			uneq[i].Hide();
		}

		UpdateGnb();
		return;
	}


	leftTab.Show();

	// 离开 ui_Server 页后恢复右上 4 图标
	for( int i = 0; i < 4; i++ )
		topIcon[i].Show();

	if( mode == MODE_GRID )
	{
		m_iSection = 0;	// 默认落在“武器”页签
		m_iCat = ( cat < 0 || cat > 3 ) ? 0 : cat;
		// 不再强制回到“背包”页签：沿用上次停留的页签，
		// 只同步左面板内容，避免返回/重新进入仓库被重置
		Refresh();
		view.ResetScroll();
		m_iDirtyRefresh = 2;	// 下一帧再补刷一次，解决首帧武器不显示

		cards.Hide();
		view.Show();
		sectionBar.Show();
		equipped.Show();
		SetLeftTabArt( false );

		UpdateUneq();
	}
	else
	{
		SetLeftTabArt( false );
		RefreshHome();

		sectionBar.Hide();
		cards.Hide();
		stub.Hide();
		equipped.Hide();

		tabPri.Hide(); tabSec.Hide(); tabKni.Hide(); tabGrn.Hide();
		viewHint.Hide();
		view.Hide();

		for( int i = 0; i < 7; i++ )
			uneq[i].Hide();
	}

	UpdateGnb();
}

// 加入别人的房间：先弹 MsgWnd「ENTERING THE GAME ROOM, PLEASE WAIT.」，走完再进房间
void CMenuArmory::BeginEnterRoom()
{
	CRoomList::Room r = roomList.At( roomList.m_iSel );

	// 满员且已在游戏中的房间不允许加入（满员但还在等候的可以进）
	if( r.cur >= r.cap && r.status == 1 )
	{
		EngFuncs::PlayLocalSound( uiSoundLaunch );
		return;
	}

	m_bEnterRoomAfterMsg = true;
	m_iMsgNext = MODE_GAMEROOM;
	m_iMsgStart = uiStatic.realTime;
	m_iMsgDur = 900;
	m_iMsgPressOk = false;
	EngFuncs::PlayLocalSound( uiSoundLaunch );
}

void CMenuArmory::BeginStartGame( const char *map, int bots )
{
	if( !map || !map[0] ) return;

	Q_strncpy( m_szStartMap, map, sizeof( m_szStartMap ) );
	m_iStartBots = bots;

	m_bStartGameAfterMsg = true;
	m_iMsgNext = MODE_GAMEROOM;
	m_iMsgStart = uiStatic.realTime;
	m_iMsgDur = 900;
	m_iMsgPressOk = false;
	EngFuncs::PlayLocalSound( uiSoundLaunch );
}

static void ArmoryBeginStartGame( const char *map, int bots )
{
	if( g_pArmory )
	{
		g_pArmory->BeginStartGame( map, bots );
		return;
	}

	// 没有仓库界面时退回直接开图
	ArmoryStartGameHide();
	StartGameFromRoom( map, bots );
}

void CMenuArmory::SetStub( int stubValue )
{
	m_iStub = stubValue;

	if( stubValue )
	{
		sectionBar.Hide();
		cards.Hide();
		view.Hide();
		equipped.Hide();
		tabPri.Hide(); tabSec.Hide(); tabKni.Hide(); tabGrn.Hide();
		viewHint.Hide();
		gameRoom.Hide();
		stub.Show();

		for( int i = 0; i < 7; i++ )
			uneq[i].Hide();
	}
	else
	{
		SetMode( m_iMode, m_iCat );
	}

	UpdateGnb();
}

void CMenuArmory::UpdateGnb()
{
	for( int i = 0; i < 4; i++ )
		gnb[i].SetActive( m_iMode == MODE_GRID && i == 1 );

	// 四个 GNB 按钮同一规则：进入对应页面后只是不画自己的 TGA，
	// 按钮始终可见可点（不用 Hide，避免把入口关掉）
	for( int i = 0; i < 4; i++ )
	{
		// 频道页：4 个 GNB 按钮位置与 ChannelBG 上的烤图完全重合，
		// 直接画自己的 TGA 并保留点击（当前页没有“高亮态”）
		if( m_iMode == MODE_CHANNEL || m_iMode == MODE_ROOM )
		{
			gnb[i].Show();
			gnb[i].m_bNoDraw = false;
			gnb[i].m_bNoHoverSound = false;
			continue;
		}

		// ui_Server 页仍是独立全屏界面，不显示顶部 GNB
		if( m_iMode == MODE_SERVER )
		{
			gnb[i].Hide();
			gnb[i].m_bNoDraw = false;
			gnb[i].m_bNoHoverSound = false;
			continue;
		}

		gnb[i].Show();

		bool cur;
		if( i == 1 )	// 个人仓库：装备网格页
			cur = ( m_iMode == MODE_GRID && m_iStub == 0 );
		else			// 超值礼包/游戏商城/积分商城：stub = idx+1
			cur = ( m_iStub == i + 1 );

		gnb[i].m_bNoDraw = cur;
		gnb[i].m_bNoHoverSound = cur;
	}
}

void CMenuArmory::SetSection( int sec )
{
	if( m_iMode != MODE_GRID )
		return;

	if( sec < 0 || sec > 2 )
		return;

	m_iSection = sec;
	m_iStub = 0;
	sectionBar.m_iActive = sec;

	// 武器页用 m_iCat 记主/副/近战/投掷，道具页用 m_iCat 记功能/名片/喷漆，
	// 两边序号含义不同，切页时一律回到第 0 个，避免进道具页先停在「名片」
	if( sec != 0 )
		m_iCat = 0;

	// 角色页左栏是立绘面板，武器/道具页回到背包面板
	if( sec != 1 )
		SetLeftTabArt( false );

	Refresh();
	view.ResetScroll();
}

void CMenuArmory::SetCategory( int cat )
{
	if( cat < 0 || cat > 4 ) return;

	// 角色页：四个子页签是 角色/头/上衣/裤子，目前只有「角色」有内容
	if( m_iSection == 1 )
	{
		if( cat == 0 )
		{
			m_iSubTab = 0;
			UpdateTabs();
		}
		else
		{
			Con_Printf( "This category is not open yet, showing character list.\n" );
			m_iSubTab = 0;
			UpdateTabs();
		}
		return;
	}

	// 道具页：0 功能道具（护甲） / 1 名片 / 2 喷漆
	if( m_iSection == 2 )
	{
		if( cat > 2 ) return;

		m_iCat = cat;
		Refresh();
		view.ResetScroll();
		return;
	}

	m_iCat = cat;
	Refresh();
	view.ResetScroll();
}

void CMenuArmory::SetBackpack( int idx )
{
	if( idx < 0 || idx > 6 ) return;

	g_iArmoryBp = idx + 1;

	char szVal[8];
	snprintf( szVal, sizeof( szVal ), "%d", g_iArmoryBp );
	EngFuncs::CvarSetString( "cl_active_backpack", szVal );

	if( m_iMode == MODE_GRID )
	{
		Refresh();
		view.ResetScroll();
	}
	else
		RefreshHome();
}

void CMenuArmory::ActivateCard( int card )
{
	if( card < 0 || card > 6 ) return;
	SetMode( MODE_GRID, g_iCardCats[card] );
}

void CMenuArmory::EquipCell( int cellIndex )
{
	if( cellIndex < 0 || cellIndex >= m_iCellCount )
		return;

		int slot = m_cellSlot[cellIndex];
	int val  = m_cellVal[cellIndex];

	if( slot < 0 || val < 0 )
		return;

	// 名片页的格子：slot=200，val=名片序号，点一下就是换这张名片
	if( slot == 200 )
	{
		if( val < 0 || val >= ARRSIZE( g_szNameCards ) )
			return;

		EngFuncs::CvarSetString( "cl_namecard", g_szNameCards[val] );
		Refresh();
		return;
	}

	// 角色页的格子：slot=100，val=角色序号，点一下就是换上这个角色
	if( slot == 100 )
	{
		ArmoryCharPick( val, view.CharSide( cellIndex ) );
		return;
	}

	char key[64];

	if( slot == 3 )
	{
		if( val < 1 )
			return;		// NONE 不发枪，只当占位

		// 同一种雷已经挂在任意一个雷位 → 不允许再装备一次
		for( int g = 3; g <= 5; g++ )
		{
			char gkey[64];
			BuildKey( gkey, sizeof( gkey ), g_iArmoryBp, g_Slots[g].suffix );

			const char *gv = EngFuncs::GetCvarString( gkey );

			if( gv && gv[0] && !stricmp( gv, g_Slots[3].values[val] ) )
			{
				Con_Printf( "%s is already equipped in slot G%d, cannot equip twice.\n", g_szGrenadeNames[val], g - 2 );
				return;
			}
		}

		// 投掷物：塞进第一个空的雷位，满了替换 G1
		int target = 3;

		for( int g = 3; g <= 5; g++ )
		{
			char gkey[64];
			BuildKey( gkey, sizeof( gkey ), g_iArmoryBp, g_Slots[g].suffix );
			const char *gval = EngFuncs::GetCvarString( gkey );

			if( !gval || !gval[0] )
			{
				target = g;
				break;
			}
		}

		BuildKey( key, sizeof( key ), g_iArmoryBp, g_Slots[target].suffix );
		EngFuncs::CvarSetString( key, g_Slots[3].values[val] );
	}
	else
	{
		BuildKey( key, sizeof( key ), g_iArmoryBp, g_Slots[slot].suffix );
		EngFuncs::CvarSetString( key, g_Slots[slot].values[val] );
	}

	Refresh();
}

void CMenuArmory::RefreshHome()
{
	UpdateTabs();
}

void CMenuArmory::Refresh()
{
	ArmoryBuildSlotLists();

	// 只在仓库网格页真正重建界面。房间/频道/服务器/过场页调用 Refresh 时，
	// 角色页那套画件（立绘、角色卡、阵营牌、页签）会被重新 Show 出来压在房间底图上，
	// 看起来就像「切阵营跳出个人仓库」——所以这些模式下直接不重建，
	// 等真正回到 MODE_GRID 时 SetMode 会再调一次。
	if( m_iMode != MODE_GRID )
		return;

	int n = 0;

	sectionBar.m_iActive = m_iSection;
	viewHint.Hide();

	// 道具页的「功能道具（护甲）」和「名片」都用 UI_Shop2/UniBox1.tga 做格子框
	view.m_bItemMode = ( m_iSection == 2 && m_iCat <= 1 );
	view.m_bCardMode = ( m_iSection == 2 && m_iCat == 1 );

	// 只有“武器”页签下的主/副/近战武器有耐久与维修；
	// 道具（护甲）和投掷物页不显示维修按钮和耐久条
	view.m_bShowRepair = ( m_iSection == 0 && m_iCat != 3 );

	if( m_iSection == 1 )
	{
		// 角色页：左栏换成立绘面板，右侧画 2x3 角色卡；没有可装备武器格
		view.Hide();
		view.SetCount( 0 );
		m_iCellCount = 0;
		stub.Hide();

		tabPri.Show(); tabSec.Show(); tabKni.Show(); tabGrn.Show();

		SetLeftTabArt( true );

		// 复用武器网格：同样的格子尺寸/位置/焦点框，只是内容换成角色
		view.m_bCharMode = true;
		view.m_bShowRepair = false;
		view.Show();

		int sel = CharSelected();
		int selSide = g_iCharSelSide;
		int cn = 0;

		for( int i = 0; i < CHAR_MAX && cn < MAX_CELLS; i++ )
		{
			if( !CharOwned( i ) && i != sel )
				continue;

			// 卡片用 item 文件夹里的小卡图，左边大预览再用立绘
			view.SetEntry( cn, g_Chars[i].name, g_Chars[i].card, i == sel, 100, i );
			view.m_iCharSide[cn] = ( i == sel ) ? selSide : 0;
			m_cellSlot[cn] = 100;
			m_cellVal[cn] = i;
			cn++;
		}

		m_iCellCount = cn;
		view.SetCount( cn );

		m_bPreviewSide = ( selSide != 0 );

		grBtn.Show();
		blBtn.Show();

		// 两张阵营牌改成 Draw() 里自己画（保证两张都显示），按钮本身只留点击区
		grBtn.m_bNoDraw = true;
		grBtn.m_bNoHoverSound = true;
		blBtn.m_bNoDraw = true;
		blBtn.m_bNoHoverSound = true;

		repairAll.Show();

		UpdateCharPreview();
		UpdateTabs();
		UpdateUneq();
		return;
	}

	// 离开角色页：收掉角色专用控件，网格切回武器模式
	view.m_bCharMode = false;
	charPreview.Hide();
	grBtn.Hide();
	blBtn.Hide();
	repairAll.Hide();

	stub.Hide();
	view.Show();

	if( m_iSection == 2 )
	{
		// 道具面板：三个二级页签 = 功能道具（护甲） / 名片 / 喷漆
		tabPri.Show(); tabSec.Show(); tabKni.Show(); tabGrn.Hide();
		viewHint.Hide();

		if( m_iCat == 1 )
		{
			// 名片页：把 NameCard 文件夹里那 165 张名片条列成格子，点一下就是换名片
			const char *curSel = EngFuncs::GetCvarString( "cl_namecard" );

			for( int i = 0; i < ARRSIZE( g_szNameCards ) && n < MAX_CELLS; i++ )
			{
				char icon[96];
				snprintf( icon, sizeof( icon ), "gfx/shell/armory/item/%s", g_szNameCards[i] );

				bool eq = ( curSel && curSel[0] && !stricmp( curSel, g_szNameCards[i] ) );

				m_cellSlot[n] = 200;
				m_cellVal[n] = i;

				view.SetEntry( n, "", icon, eq, 200, i );
				n++;
			}

			m_iCellCount = n;
			view.SetCount( n );

			UpdateTabs();
			UpdateUneq();
			return;
		}

		if( m_iCat >= 2 )
		{
			// 喷漆：游戏里还没有对应道具，先给空的装备网格 + 提示
			m_iCellCount = 0;
			view.SetCount( 0 );

			viewHint.SetText( m_iCat == 1 ? "No name cards yet" : "No sprays yet" );
			viewHint.Show();

			UpdateTabs();
			UpdateUneq();
			return;
		}

		int slot = 6;
		int cur = SlotValue( slot );

		for( int v = 0; v < g_Slots[slot].count && n < MAX_CELLS; v++ )
		{
			char icon[64];
			BuildIcon( icon, sizeof( icon ), slot, v );

			m_cellSlot[n] = slot;
			m_cellVal[n] = v;

			view.SetEntry( n, g_Slots[slot].names[v], icon, v == cur, slot, v );
			n++;
		}

		m_iCellCount = n;
		view.SetCount( n );
		UpdateTabs();
		UpdateUneq();
		return;
	}

	// 武器面板：4 个分类页签

	if( m_iCat == 3 )
	{
		// 投掷物：三格共用一张表
		int cur[4];

		for( int v = 0; v < g_Slots[3].count; v++ )
			cur[v] = 0;

		for( int g = 3; g <= 5; g++ )
		{
			char gkey[64];
			BuildKey( gkey, sizeof( gkey ), g_iArmoryBp, g_Slots[g].suffix );

			int iv = IndexOfValue( g_Slots[3].values, g_Slots[3].count, EngFuncs::GetCvarString( gkey ) );

			if( iv > 0 ) cur[iv] = 1;
		}

		for( int v = 0; v < g_Slots[3].count && n < MAX_CELLS; v++ )
		{
			char icon[64];

			BuildIcon( icon, sizeof( icon ), 3, v );

			m_cellSlot[n] = 3;
			m_cellVal[n] = v;

			view.SetEntry( n, g_szGrenadeNames[v], icon, cur[v] != 0, 3, v );
			n++;
		}
	}
	else
	{
		int slot = m_iCat;

		int cur = SlotValue( slot );

		for( int v = 0; v < g_Slots[slot].count && n < MAX_CELLS; v++ )
		{
			char icon[64];
			BuildIcon( icon, sizeof( icon ), slot, v );

			m_cellSlot[n] = slot;
			m_cellVal[n] = v;

			view.SetEntry( n, g_Slots[slot].names[v], icon, v == cur, slot, v );
			n++;
		}
	}

	m_iCellCount = n;

	view.SetCount( n );

	tabPri.Show(); tabSec.Show(); tabKni.Show(); tabGrn.Show();

	UpdateTabs();
	UpdateUneq();
}

void CMenuArmory::Back()
{
	if( m_iMode == MODE_INTRO )
	{
		// 过场阶段按返回 = 不进仓库，直接回主菜单
		introArt.Hide();
		introHint.Hide();
		Hide();
		UI_Main_Menu();
		return;
	}

	if( m_iStub )
	{
		// 这四个是独立页：不管从个人仓库还是另一个独立页跳过来，
		// 返回一律回到最初点开仓库时的列表页（界面1/2/3/房间内）
		int from = m_iStubFrom;
		m_iStubFrom = MODE_HOME;

		if( from == MODE_GRID || from == MODE_HOME )
			from = m_iGridFrom;

		// 房间内（界面4）也是合法来源，原路回界面4
		if( from == MODE_SERVER || from == MODE_CHANNEL || from == MODE_ROOM || from == MODE_GAMEROOM )
		{
			m_iGridFrom = MODE_HOME;
			SetMode( from, 0 );
		}
		else
		{
			SetMode( m_iMode, m_iCat );
		}

		return;
	}

	if( m_iMode == MODE_SERVER )
	{
		// ui_Server 页按返回 = 退出仓库流程，回主菜单
		serverPanel.Hide();
		serverEnter.Hide();
		serverRep.Hide();
		serverExit.Hide();

		channelPanel.Hide();
		channelList.Hide();
		channelEnter.Hide();
		channelRep.Hide();
		serverMode.Hide();
		Hide();
		UI_Main_Menu();
		return;
	}

	if( m_iMode == MODE_GRID )
	{
		m_iSection = 0;
		m_iStub = 0;

		// 从界面1/2/3/房间内点开仓库的，返回时原路退回那个界面；其余仍回主页
		int from = m_iGridFrom;
		m_iGridFrom = MODE_HOME;

		if( from == MODE_SERVER || from == MODE_CHANNEL || from == MODE_ROOM || from == MODE_GAMEROOM )
			SetMode( from, 0 );
		else
			SetMode( MODE_HOME );

		return;
	}

	char szVal[8];
	snprintf( szVal, sizeof( szVal ), "%d", g_iArmoryBp );
	EngFuncs::CvarSetString( "cl_active_backpack", szVal );

	// 离开仓库，停掉仓库 BGM
	EngFuncs::PlayBackgroundTrack( NULL, NULL );

	// 进仓库时已经把旧菜单栈清空，直接 Hide 会停在空菜单上，
	// 所以退出时显式回主菜单
	Hide();
	UI_Main_Menu();
}

static const char *g_pOldUiSoundLaunch = NULL;
static const char *g_pOldUiSoundRollOver = NULL;

// 退出仓库后必须把全局缩放恢复到引擎菜单的默认口径：
// 仓库页是 scaleX=ScreenWidth/1024、scaleY=ScreenHeight/768，
// 而旧菜单用 scaleX=scaleY=ScreenHeight/768，混用就会整体偏移
static void MenuRestoreScale( void )
{
	if( ScreenWidth * 3 < ScreenHeight * 4 )
	{
		uiStatic.scaleX = uiStatic.scaleY = ScreenWidth / 1024.0f;
		uiStatic.yOffset = ( ScreenHeight / 2.0f ) / uiStatic.scaleX - 768 / 2;
	}
	else
	{
		uiStatic.scaleX = uiStatic.scaleY = ScreenHeight / 768.0f;
		uiStatic.yOffset = 0;
	}

	uiStatic.width = ScreenWidth / uiStatic.scaleX;
}

void CMenuArmory::Hide()
{
	// 先还原缩放，再关窗：BaseClass::Hide 会触发上一层的绘制
	uiStatic.scaleX = m_flOldSX;
	uiStatic.scaleY = m_flOldSY;
	BaseClass::Hide();
	MenuRestoreScale();

	// 恢复主菜单原有的按钮音
	if( g_pOldUiSoundLaunch )
	{
		uiSoundLaunch = g_pOldUiSoundLaunch;
		uiSoundRollOver = g_pOldUiSoundRollOver;
	}
}

void CMenuArmory::Show()
{
	// iOS 上菜单画布不是 1024 宽：scaleX=scaleY=ScreenHeight/768 时，
	// uiStatic.width = ScreenWidth/scaleX ≈ 1664，界面按 1024 画只占左边 61%，
	// 右边露出游戏/上一个界面的画面（看起来像旧界面没关掉）。
	// 仓库这一页按整屏铺：横向比例单独算，1024x768 正好填满屏幕。
	m_flOldSX = uiStatic.scaleX;
	m_flOldSY = uiStatic.scaleY;
	uiStatic.scaleX = ScreenWidth / 1024.0f;
	uiStatic.scaleY = ScreenHeight / 768.0f;

	BaseClass::Show();

	// 新界面不用原主菜单的 gamestartup 背景音
	EngFuncs::PlayBackgroundTrack( NULL, NULL );

	// 新界面的按钮音：点击 BT_CL.wav，鼠标悬停 BT_H.wav；
	// 只在第一次进入时保存旧值，Hide 时恢复，不影响主菜单
	if( !g_pOldUiSoundLaunch )
	{
		g_pOldUiSoundLaunch = uiSoundLaunch;
		g_pOldUiSoundRollOver = uiSoundRollOver;
	}
	uiSoundLaunch = "sound/UI/BT_CL.wav";
	uiSoundRollOver = "sound/UI/BT_H.wav";

	const char *ab = EngFuncs::GetCvarString( "cl_active_backpack" );
	g_iArmoryBp = ( ab && ab[0] ) ? atoi( ab ) : 1;

	if( g_iArmoryBp < 1 || g_iArmoryBp > 7 )
		g_iArmoryBp = 1;

	// 先放一张 LobbyHome 过场图，点击后才进仓库界面
	SetMode( MODE_INTRO );
}

static void BackCb( CMenuBaseItem *pSelf, void *pExtra )
{
	( void )pSelf;
	( void )pExtra;

	if( g_pArmory ) g_pArmory->Back();
}

void CMenuArmory::_Init()
{
	for( int i = 0; i < 6; i++ )
		m_bQjMd[i] = ( i == 0 );
	g_pArmory = this;

	// 全屏仓库底图（CF 个人仓库 800x600 铺满 1024x768 虚拟空间）
	bgPic.SetPicture( ART_BG );
	bgPic.iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	AddItem( bgPic );

	// 页签条改为可点切换：背包 <-> 角色（WeaponLeftTab / CharLeftTab）
	leftTab.m_pPage = this;
	leftTab.iFlags = QMF_MOUSEONLY | QMF_SILENT;
	AddItem( leftTab );

	// 角色页签的左面板底图（背包页签时隐藏）
	charBg.SetPicture( "gfx/shell/armory/MyCharBg.tga" );
	charBg.SetRenderMode( QM_DRAWTRANS );
	charBg.iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	AddItem( charBg );

	// 角色页：左面板立绘预览 + 保卫者/潜伏者切换
	charPreview.iFlags = QMF_INACTIVE | QMF_MOUSEONLY | QMF_SILENT;
	charPreview.Hide();
	AddItem( charPreview );

	grBtn.Setup3( "gfx/shell/armory/UniGRFocus.tga", "gfx/shell/armory/UniGRFocus.tga", "gfx/shell/armory/UniGRDown.tga" );
	grBtn.onActivated = CEventCallback( CharSideCb, (void *)0 );
	grBtn.Hide();
	AddItem( grBtn );

	blBtn.Setup3( "gfx/shell/armory/UniBLFocus.tga", "gfx/shell/armory/UniBLFocus.tga", "gfx/shell/armory/UniBLDown.tga" );
	blBtn.onActivated = CEventCallback( CharSideCb, (void *)1 );
	blBtn.Hide();
	AddItem( blBtn );

	// 维修所有（角色页右上按钮，功能性：把当前页装备耐久拉满）
	repairAll.Setup3( "gfx/shell/armory/UI_Character_Uniform/RepairAllWpUp.tga",
		"gfx/shell/armory/UI_Character_Uniform/RepairAllWpFocus.tga",
		"gfx/shell/armory/UI_Character_Uniform/RepairAllWpDown.tga" );
	repairAll.onActivated = CEventCallback( RepairAllCb, NULL );
	repairAll.Hide();
	AddItem( repairAll );



	// ui_Server 页：底图 + 进入/刷新/关闭
	AddItem( serverPanel );

	serverEnter.Setup3( "gfx/shell/armory/ui_Server/ServerEnterUp.tga",
		"gfx/shell/armory/ui_Server/ServerEnterFocus.tga",
		"gfx/shell/armory/ui_Server/ServerEnterDown.tga" );
	serverEnter.onActivated = CEventCallback( ServerCb, (void *)1 );
	AddItem( serverEnter );

	serverRep.Setup3( "gfx/shell/armory/ui_Server/RefreshUp.tga",
		"gfx/shell/armory/ui_Server/RefreshF.tga",
		"gfx/shell/armory/ui_Server/RefreshD.tga" );
	serverRep.onActivated = CEventCallback( ServerCb, (void *)2 );
	AddItem( serverRep );

	serverExit.Setup3( "gfx/shell/armory/ui_Server/Exit2Up.tga",
		"gfx/shell/armory/ui_Server/Exit2Focus.tga",
		"gfx/shell/armory/ui_Server/Exit2Down.tga" );
	serverExit.onActivated = CEventCallback( ServerCb, (void *)3 );
	AddItem( serverExit );

	serverMode.m_pPage = this;
	AddItem( serverMode );

	// ui_Channel 频道列表页
	channelPanel.SetRect( 0, 0, 1024, 768 );
	channelPanel.Hide();
	AddItem( channelPanel );

	channelList.SetRect( 350, 160, 651, 368 );
	channelList.m_pPage = this;
	channelList.Hide();
	AddItem( channelList );

	channelEnter.Setup3( "gfx/shell/armory/UI_Channel/ChannelEnterUP.tga",
		"gfx/shell/armory/UI_Channel/ChannelEnterFocus.tga",
		"gfx/shell/armory/UI_Channel/ChannelEnterDown.tga" );
	channelEnter.onActivated = CEventCallback( ChannelCb, (void *)1 );
	AddItem( channelEnter );

	channelRep.Setup3( "gfx/shell/armory/UI_Channel/RefreshUP.tga",
		"gfx/shell/armory/UI_Channel/RefreshFOCUS.tga",
		"gfx/shell/armory/UI_Channel/RefreshDown.tga" );
	channelRep.onActivated = CEventCallback( ChannelCb, (void *)2 );
	AddItem( channelRep );
	// ui_RoomList 房间列表页
	roomPanel.SetRect( 0, 0, 1024, 768 );
	roomPanel.Hide();
	AddItem( roomPanel );

	roomList.SetRect( 343, 159, 634, 370 );
	roomList.m_pPage = this;
	roomList.Hide();
	AddItem( roomList );

	roomInfo.SetRect( 14, 168, 320, 305 );
	roomInfo.Hide();
	AddItem( roomInfo );

	roomEnter.Setup3( "gfx/shell/armory/UI_RoomList/RoomEnterup.tga",
		"gfx/shell/armory/UI_RoomList/RoomEnterFocus.tga",
		"gfx/shell/armory/UI_RoomList/RoomEnterDown.tga" );
	roomEnter.onActivated = CEventCallback( RoomCb, (void *)1 );
	roomEnter.Hide();
	AddItem( roomEnter );

	roomMake.Setup3( "gfx/shell/armory/UI_RoomList/MakeRoomup.tga",
		"gfx/shell/armory/UI_RoomList/MakeRoomFocus.tga",
		"gfx/shell/armory/UI_RoomList/MakeRoomDown.tga" );
	roomMake.onActivated = CEventCallback( RoomMakeCb, (void *)0 );
	roomMake.Hide();
	AddItem( roomMake );

	roomMission.Setup3( "gfx/shell/armory/UI_RoomList/Mission_Up.tga",
		"gfx/shell/armory/UI_RoomList/Mission_Focus.tga",
		"gfx/shell/armory/UI_RoomList/Mission_Down.tga" );
	roomMission.Hide();
	AddItem( roomMission );

	roomTutorial.Setup3( "gfx/shell/armory/UI_RoomList/TutorialUp.tga",
		"gfx/shell/armory/UI_RoomList/TutorialFocus.tga",
		"gfx/shell/armory/UI_RoomList/TutorialDown.tga" );
	roomTutorial.Hide();
	AddItem( roomTutorial );

	roomQuick.Setup3( "gfx/shell/armory/UI_RoomList/Quickjoinup.tga",
		"gfx/shell/armory/UI_RoomList/QuickjoinFocus.tga",
		"gfx/shell/armory/UI_RoomList/QuickjoinDown.tga" );
	roomQuick.onActivated = CEventCallback( QuickJoinCb, (void *)0 );
	roomQuick.Hide();
	AddItem( roomQuick );


	roomQuickSet.Setup3( "gfx/shell/armory/UI_RoomList/QuickJoinSettingUp.tga",
		"gfx/shell/armory/UI_RoomList/QuickJoinSettingFocus.tga",
		"gfx/shell/armory/UI_RoomList/QuickJoinSettingDown.tga" );
	roomQuickSet.onActivated = CEventCallback( QuickJoinCb, (void *)0 );
	roomQuickSet.Hide();
	AddItem( roomQuickSet );

	// 第四界面：进入别人房间（RoomBG 全屏自绘）
	gameRoom.SetRect( 0, 0, 1024, 768 );
	gameRoom.Hide();
	AddItem( gameRoom );

	// 顶部 GNB：超值礼包 / 个人仓库 / 游戏商城 / 积分商城
	const char *gnbArt[4][3] =
	{
		{ "gfx/shell/armory/UI_GNB/GachaShopUp.tga", "gfx/shell/armory/UI_GNB/GachaShopFocus.tga", "gfx/shell/armory/UI_GNB/GachaShopDown.tga" },
		{ "gfx/shell/armory/UI_GNB/Invenup.tga",     "gfx/shell/armory/UI_GNB/InvenFocus.tga",     "gfx/shell/armory/UI_GNB/Invendown.tga" },
		{ "gfx/shell/armory/UI_GNB/Shopup.tga",      "gfx/shell/armory/UI_GNB/ShopFocus.tga",      "gfx/shell/armory/UI_GNB/Shopdown.tga" },
		{ "gfx/shell/armory/UI_GNB/PointMallup.tga", "gfx/shell/armory/UI_GNB/PointMallFocus.tga", "gfx/shell/armory/UI_GNB/PointMallDown.tga" }
	};

	for( int i = 0; i < 4; i++ )
	{
		gnb[i].Setup3( gnbArt[i][0], gnbArt[i][1], gnbArt[i][2] );
		gnb[i].onActivated = CEventCallback( GnbCb, (void *)(intptr_t)i );
		AddItem( gnb[i] );
	}

	// 顶栏右侧：返回 / 好友 / 设置 / 退出
	const char *iconArt[4][3] =
	{
		{ "gfx/shell/armory/UI_GNB/BackUp.tga",    "gfx/shell/armory/UI_GNB/Backfocus.tga",    "gfx/shell/armory/UI_GNB/Backdown.tga" },
		{ "gfx/shell/armory/UI_GNB/BuddyUp.tga",   "gfx/shell/armory/UI_GNB/Buddyfocus.tga",   "gfx/shell/armory/UI_GNB/Buddydown.tga" },
		{ "gfx/shell/armory/UI_GNB/Optionup.tga",  "gfx/shell/armory/UI_GNB/OptionFocus.tga",  "gfx/shell/armory/UI_GNB/Optiondown.tga" },
		{ "gfx/shell/armory/UI_GNB/ExitUp.tga",    "gfx/shell/armory/UI_GNB/Exitfocus.tga",    "gfx/shell/armory/UI_GNB/Exitdown.tga" }
	};

	for( int i = 0; i < 4; i++ )
	{
		topIcon[i].Setup3( iconArt[i][0], iconArt[i][1], iconArt[i][2] );
		topIcon[i].onActivated = CEventCallback( IconCb, (void *)(intptr_t)i );
		AddItem( topIcon[i] );
	}

	// 左列装备槽 / 雷位的“解除”（三个雷位共用一个）
	for( int i = 0; i < 3; i++ )
	{
		uneq[i].m_iSlot = i;
		AddItem( uneq[i] );
	}

	// 三个雷位各配一个“解除”，只清自己那一格
	for( int i = 3; i <= 5; i++ )
	{
		uneq[i].m_iSlot = i;
		AddItem( uneq[i] );
	}

	// 分区条（武器 / 角色 / 道具 / 编辑，后两个标签保留原图装饰）
	AddItem( sectionBar );

	// 分类页签
	tabPri.Setup3( "gfx/shell/armory/MainTabUp.tga", "gfx/shell/armory/MainTabFocus.tga", "gfx/shell/armory/MainTabDown.tga" );
	tabPri.onActivated = CEventCallback( TabCb, (void *)0 );
	AddItem( tabPri );

	tabSec.Setup3( "gfx/shell/armory/SubTabUp.tga", "gfx/shell/armory/SubTabFocus.tga", "gfx/shell/armory/SubTabDown.tga" );
	tabSec.onActivated = CEventCallback( TabCb, (void *)1 );
	AddItem( tabSec );

	tabKni.Setup3( "gfx/shell/armory/KnifeTabUp.tga", "gfx/shell/armory/KnifeTabFocus.tga", "gfx/shell/armory/KnifeTabDown.tga" );
	tabKni.onActivated = CEventCallback( TabCb, (void *)2 );
	AddItem( tabKni );

	tabGrn.Setup3( "gfx/shell/armory/ThrowTabUp.tga", "gfx/shell/armory/ThrowTabFocus.tga", "gfx/shell/armory/ThrowTabDown.tga" );
	tabGrn.onActivated = CEventCallback( TabCb, (void *)3 );
	AddItem( tabGrn );

	// 道具页空分类提示（名片 / 喷漆 目前没有可用道具时显示）
	viewHint.SetText( "No items in this category" );
	AddItem( viewHint );

	// 7 个背包按钮
	const char *bagArt[7][3] =
	{
		{ "gfx/shell/armory/bag1up.tga",  "gfx/shell/armory/Bag1Focus.tga", "gfx/shell/armory/Bag1Down.tga" },
		{ "gfx/shell/armory/Bag2up.tga",  "gfx/shell/armory/Bag2Focus.tga", "gfx/shell/armory/Bag2Down.tga" },
		{ "gfx/shell/armory/Bag3up.tga",  "gfx/shell/armory/Bag3Focus.tga", "gfx/shell/armory/Bag3Down.tga" },
		{ "gfx/shell/armory/Bag4up.tga",  "gfx/shell/armory/Bag4Focus.tga", "gfx/shell/armory/Bag4Down.tga" },
		{ "gfx/shell/armory/Bag5up.tga",  "gfx/shell/armory/Bag5Focus.tga", "gfx/shell/armory/Bag5Down.tga" },
		{ "gfx/shell/armory/Bag6up.tga",  "gfx/shell/armory/Bag6Focus.tga", "gfx/shell/armory/Bag6Down.tga" },
		{ "gfx/shell/armory/Bag7up.tga",  "gfx/shell/armory/Bag7Focus.tga", "gfx/shell/armory/Bag7Down.tga" }
	};

	for( int i = 0; i < 7; i++ )
	{
		bag[i].Setup3( bagArt[i][0], bagArt[i][1], bagArt[i][2] );
		bag[i].onActivated = CEventCallback( BagCb, (void *)(intptr_t)i );
		AddItem( bag[i] );
	}

	AddItem( equipped );

	view.colorBase = PackRGBA( 232, 222, 198, 255 );
	view.colorFocus = PackRGBA( 255, 255, 255, 255 );
	AddItem( view );

	cards.eFocusAnimation = QM_HIGHLIGHTIFFOCUS;
	AddItem( cards );

	stub.m_pPage = this;
	AddItem( stub );

	// 过场最后注册：绘制顺序在最上，一张不透明的全屏图盖住整套仓库控件，
	// 下面的控件保持原状态，不需要逐个 Hide/Show，点完直接进主页
	introArt.SetArt( g_szLobbyArt[0] );
	introArt.Hide();
	AddItem( introArt );


	introHint.Hide();
	AddItem( introHint );


	back.SetNameAndStatus( "Done", "Save this backpack and go back" );
	back.SetPicture( "gfx/shell/armory/BackUp.tga" );
	back.onActivated = CEventCallback( BackCb, NULL );
	AddItem( back );
}

void CMenuArmory::_VidInit()
{
	// 分辨率变化后重新铺满（和 Show() 里同一套口径）
	float oldSX = uiStatic.scaleX, oldSY = uiStatic.scaleY, oldYOff = uiStatic.yOffset;
	int oldW = uiStatic.width;

	uiStatic.scaleX = ScreenWidth / 1024.0f;
	uiStatic.scaleY = ScreenHeight / 768.0f;

	// vid_restart（开图/改分辨率）之后旧图片句柄全部失效，
	// 这里把缓存清掉，下一帧按需重新 PIC_Load，避免拿着废句柄画图闪退
	gameRoom.m_hBg = gameRoom.m_hPanel = 0;
	gameRoom.m_hBagSide = 0;
	for( int i = 0; i < 4; i++ )
		gameRoom.m_hSide[i] = 0;
	gameRoom.m_hWp[0] = gameRoom.m_hWp[1] = 0;

	channelPanel.m_hBg = 0;
	channelList.m_hBarBg = channelList.m_hBar = channelList.m_hBarRed = 0;

	m_hMsgDim = m_hMsgWnd = 0;
	m_hQjBg = m_hQjDim = 0;
	m_hMrBg = m_hMrDim = m_hMrChk = 0;

	// 这个函数在开图/改分辨率时会被调用；如果仓库页当前并没有显示，
	// 就不能把它那套 scaleX 留在全局，否则旧菜单会整体偏移
	// 注意：Hide 之后 menuActive/rootActive 仍可能指向本页，必须用窗口栈判断
	if( !IsVisible() )
	{
		uiStatic.scaleX = oldSX;
		uiStatic.scaleY = oldSY;
		uiStatic.yOffset = oldYOff;
		uiStatic.width = oldW;
	}
	else
	{
		uiStatic.width = ScreenWidth / uiStatic.scaleX;
	}

	bgPic.SetRect( 0, 0, 1024, 768 );

	// 背包/角色 页签条：虚拟 15..321 / 282..338，正好盖住底图那块斜纹带的下半段
	// 整张 WeaponLeftTab（236x59）一次画完：横向铺到面板内宽 15..330，纵向 276..340
	leftTab.SetRect( 20, 268, 302, 74 );	// 整张一次画，右端停在面板内侧黑边沟（虚拟 314）

	// MyCharBg 241x326，按同宽等比铺在页签条下方（右缘与页签条对齐）
	charBg.SetRect( 20, 342, 302, (int)( 302.0f * 326.0f / 241.0f ) );

	// 立绘预览压在 MyCharBg 的空白区（避开右边那条装备槽 x≈230 起）
	// 立绘大框：在两张阵营牌右边、右侧装备槽左边（参考图实测 216..625 / 600..1040 像素）
	// 立绘铺满底图左侧那一大块空白（左起 30、上起 352，右到装备槽前、下到面板底边）
	charPreview.SetRect( 30, 352, 200, 388 );

	grBtn.SetRect( 33, 354, 45, 22 );
	blBtn.SetRect( 33, 376, 45, 22 );

	repairAll.SetRect( 856, 193, 128, 26 );

	// ui_Server 三按钮坐标取自 UI_Server.ini（1024x768 虚拟空间）
	channelEnter.SetRect( 816, 536, 176, 52 );	// 进入频道
	channelRep.SetRect( 717, 536, 102, 52 );		// 刷新频道

	serverEnter.SetRect( 754, 656, 248, 72 );	// 进入
	serverRep.SetRect( 593, 656, 161, 72 );		// 刷新
	serverExit.SetRect( 948, 16, 50, 50 );		// 关闭

	// 模式列表铺在 LIST 长框里（UI_Server.ini: 349|160|632|488）
	serverMode.SetRect( 349, 160, 632, 488 );

	// 背包/角色 页签条：虚拟 15..321 / 282..338，正好盖住底图那块斜纹带的下半段
	// 整张 WeaponLeftTab（236x59）一次画完：横向铺到面板内宽 15..330，纵向 276..340


	for( int i = 0; i < 4; i++ )
		gnb[i].SetRect( GNB_X + i * ( GNB_W + GNB_GAP ), GNB_Y, GNB_W, GNB_H );

	// 房间页底部按钮：坐标直接取 UI_RoomList.ini
	roomEnter.SetRect( 898, 539, 101, 47 );
	roomMake.SetRect( 610, 539, 107, 47 );
	roomMission.SetRect( 336, 540, 78, 52 );
	roomTutorial.SetRect( 501, 539, 108, 50 );
	roomQuick.SetRect( 718, 539, 107, 47 );
	roomQuickSet.SetRect( 825, 539, 67, 47 );

	// 右上 4 图标：严丝合缝铺满底图那块黑色凹槽（virtual 842..1012 / 13..64），4 格均分 42x46
	for( int i = 0; i < 4; i++ )
		topIcon[i].SetRect( 843 + i * 42, 17, 42, 47 );

	for( int i = 0; i < 3; i++ )
		uneq[i].SetRect( 248, EQ_Y + i * EQ_DY + 56, 46, 30 );	// 35 偏高，回到 30，中心不动

	// 三个“解除”各自居中贴在对应雷位下方（窗 60 / 按钮 46 → 左偏 7），y=713
	{
		int gx[3] = { GS_X0, GS_X1, GS_X2 };
		for( int i = 0; i < 3; i++ )
			uneq[3 + i].SetRect( gx[i] + 7, 711, 46, 30 );	// 35 偏高，回到 30，中心不动
	}

	sectionBar.SetRect( SECTION_X, SECTION_Y, SECTION_W, SECTION_H );

	// 子页签等比例放大（62x25 -> 78，75x25 -> 95），横向位置按 CF 截图 500/583/665/764
	tabPri.SetRect( 500, TAB_Y, 78, TAB_H );
	tabSec.SetRect( 583, TAB_Y, 78, TAB_H );
	tabKni.SetRect( 665, TAB_Y, 95, TAB_H );
	tabGrn.SetRect( 764, TAB_Y, 95, TAB_H );
	viewHint.SetRect( GRID_X + 24, GRID_Y + 60, GRID_W - 48, 24 );

	for( int i = 0; i < 7; i++ )
		bag[i].SetRect( BAG_X0 + i * BAG_DX, BAG_Y, BAG_W, BAG_H );

	view.SetRect( GRID_X, GRID_Y, GRID_W + SB_W + 6, GRID_H );	// 右侧留出滚动条凹槽
	cards.SetRect( GRID_X, GRID_Y, GRID_W, GRID_H );
	stub.SetRect( 0, 0, 1024, 768 );
	introArt.SetRect( 0, 0, 1024, 768 );
	introHint.SetRect( 0, 0, 1024, 768 );

	equipped.SetRect( 0, 0, 1024, 768 );

	// 负坐标会被 CMenuBaseItem::CalcPosition 折到屏幕右下角（x=ScreenW+x、y=ScreenH+y），
	// 于是 PicButton 会在右下角画出一整块按钮底图（缺图时是纯白块）。改为挪到屏幕外正坐标
	back.SetRect( 1800, 1200, 40, 44 );	// CF 仓库页没有左下返回，返回统一走右上角图标
}

static CMenuArmory uiArmory;

static void ArmoryStartGameHide( void )
{
	g_bModalPanel = false;

	if( !g_pArmory || !g_pArmory->IsVisible() )	// 已经收掉就别再弹一次
		return;

	ArmoryBgmSet( NULL );	// 离开仓库停 BGM
	g_pArmory->Hide();
	MenuRestoreScale();
}



void UI_Loadout_Menu( void )
{
	// 从任何入口（主菜单 / 多人游戏→自定义）进入时，先把旧菜单栈整个清空：
	// 否则旧的窗口（角色/准心设置页、多人游戏页）会留在栈里，被
	// windowStack_t::Update 连同 prevMenu 的淡出一并画出来，露出旧界面。
	if( uiStatic.menu.menuDepth > 0 )
	{
		uiStatic.menu.menuDepth = 0;
		uiStatic.menu.rootPosition = 0;
		uiStatic.menu.menuActive = NULL;
		uiStatic.menu.rootActive = NULL;
		uiStatic.menu.prevMenu = NULL;
	}

	uiArmory.Show();
}
