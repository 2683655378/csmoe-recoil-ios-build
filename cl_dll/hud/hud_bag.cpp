// 局内「选择背包」面板（BUYSETUP 素材重做版）
//
// 面板完全由 HUD 自己绘制（不再靠 touch 按钮贴图），触摸按钮只当透明点击区：
//   - 7 个背包号按钮，三套状态贴图：
//       默认没人碰  -> gfx/vgui/bag2/n<N>.tga   (NORMALBTN_N)
//       手指按住    -> gfx/vgui/bag2/f<N>.tga   (FOCUSBTN_N，悬停)
//       当前出战背包 -> gfx/vgui/bag2/s<N>.tga   (DISABLEBTN_N，双击切换后停留)
//   - 悬停（手指按下）某个号：右侧武器槽立刻换成那个背包的武器 tga
//   - 同一个号 0.35 秒内按第二下（双击）：切这个背包（loadout_bp N），面板不关
//   - 底图 gfx/vgui/bag2/bg.tga（已把素材里烘焙的 1/2 号按钮和 Esc>取消 抹掉）
//   - 取消按钮 gfx/vgui/bag2/cancel.tga
//
// 触摸按钮命令带 '+' 前缀，引擎按下执行 "+bag_hit N"、松手执行 "-bag_hit N"，
// 正好用来做"按住=悬停、松手=复原"。

#include <stdio.h>
#include <string.h>
#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "r_texture.h"
#include "triangleapi.h"

#define BAG_ICON_MAX 64

// —— 素材路径 ——
#define BAG_TEX_BG     "gfx/vgui/bag2/bg.tga"
#define BAG_TEX_CANCEL "gfx/vgui/bag2/cancel.tga"

// —— 底图（512×512）里的布局坐标 ——
#define BAG_SRC 512.0f

#define BTN_X0    14.0f		// 1 号按钮左边界
#define BTN_STEP  65.0f		// 号与号之间的步进
#define BTN_W     62.0f
#define BTN_Y1    80.0f
#define BTN_Y2    117.0f

#define CANCEL_X1 391.0f
#define CANCEL_Y1 383.0f
#define CANCEL_X2 509.0f
#define CANCEL_Y2 420.0f

struct bag_slot_t
{
	float x1, y1, x2, y2;
	const char *suffix;
};

// 武器槽框（底图像素矩形）+ 仓库 cvar 后缀
static const bag_slot_t kBagSlots[] =
{
	{  17, 137, 295, 251, "primary"   },
	{ 303, 137, 495, 251, "secondary" },
	{  17, 275, 175, 350, "knife"     },
	{ 184, 275, 281, 350, "g1"        },
	{ 291, 275, 388, 350, "g2"        },
	{ 398, 275, 495, 350, "g3"        }
};

#define BAG_SLOT_COUNT ( (int)( sizeof( kBagSlots ) / sizeof( kBagSlots[0] ) ) )

// TOUCH_FL_CLIENT(4) | TOUCH_FL_NOEDIT(2)
#define BAG_FLAGS 6

// ——————————————————————————————————————————————
//  贴图缓存（按路径懒加载）
// ——————————————————————————————————————————————
struct bag_tex_t
{
	char			path[160];
	SharedTexture	tex;
};

static bag_tex_t s_tex[BAG_ICON_MAX];

static SharedTexture *BagTex( const char *path )
{
	if( !path || !path[0] )
		return NULL;

	for( int i = 0; i < BAG_ICON_MAX; i++ )
	{
		if( s_tex[i].path[0] && !strcmp( s_tex[i].path, path ) )
		{
			if( s_tex[i].tex && s_tex[i].tex->valid() )
				return &s_tex[i].tex;

			// 失效（换图后 GL 槽被清空）：按原路径重载
			s_tex[i].tex.reset();
			if( R_InitTexture( s_tex[i].tex, path ) )
				return &s_tex[i].tex;
			return NULL;
		}
	}

	for( int i = 0; i < BAG_ICON_MAX; i++ )
	{
		if( !s_tex[i].path[0] )
		{
			strncpy( s_tex[i].path, path, sizeof( s_tex[i].path ) - 1 );
			s_tex[i].path[sizeof( s_tex[i].path ) - 1] = 0;

			if( R_InitTexture( s_tex[i].tex, path ) )
				return &s_tex[i].tex;

			s_tex[i].path[0] = 0;
			return NULL;
		}
	}

	return NULL;
}

static void BagTexReset( void )
{
	for( int i = 0; i < BAG_ICON_MAX; i++ )
	{
		s_tex[i].tex.reset();
		s_tex[i].path[0] = 0;
	}
}

// ——————————————————————————————————————————————
//  绘制
// ——————————————————————————————————————————————
static void BagDraw( SharedTexture *pT, float x1, float y1, float x2, float y2, int a = 255 )
{
	if( !pT || !(*pT) || !(*pT)->valid() )
		return;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, a );
	(*pT)->Bind();
	DrawUtils::Draw2DQuadScaled( x1, y1, x2, y2 );
}

// ——————————————————————————————————————————————
//  状态
// ——————————————————————————————————————————————
static bool s_bOpen      = false;
static int  s_iSelBag    = 1;		// 当前出战背包（cl_active_backpack）
static int  s_iHoverBag  = 0;		// 手指按住预览的背包，0 = 无
static int  s_iLastTap   = 0;		// 上一次按下的号
static float s_flLastTap = 0.0f;	// 上一次按下的时间

static char s_szGyroSaved[8] = "1";
static int  s_iFinger     = -1;		// 面板独占的手指 ID

static int BagActiveBag( void )
{
	cvar_t *cv = gEngfuncs.pfnGetCvarPointer( "cl_active_backpack" );
	int n = ( cv && cv->string[0] ) ? atoi( cv->string ) : 1;

	if( n < 1 || n > 7 )
		n = 1;

	return n;
}

// 面板尺寸（虚拟坐标，与 ScreenWidth/ScreenHeight 同一套单位）
static void BagLayout( float *px, float *py, float *pw, float *ph )
{
	float sw = (float)ScreenWidth;
	float sh = (float)ScreenHeight;

	float side = sw * 0.46f;

	if( side > sh * 0.62f )
		side = sh * 0.62f;
	if( side < 8.0f )
		side = 8.0f;

	*pw = side;
	*ph = side;
	*px = ( sw - side ) * 0.5f;

	// 竖直方向：面板中心对准准心（屏心）后再下移一点
	// cl_bag_dy 单位是屏高的百分比，默认 6（即下移 6% 屏高），可直接在控制台调
	float dy = 6.0f;
	cvar_t *cv = gEngfuncs.pfnGetCvarPointer( "cl_bag_dy" );

	if( cv && cv->string[0] )
		dy = (float)atof( cv->string );

	*py = ( sh - side ) * 0.5f + sh * dy / 100.0f;

	// 别掉出屏幕底边
	if( *py + side > sh - 2.0f )
		*py = sh - side - 2.0f;
	if( *py < 2.0f )
		*py = 2.0f;
}

// 这个背包这一格装的是什么，返回图标路径（空串表示没装）
static void BagSlotIcon( int bag, const char *suffix, char *out, int size )
{
	char key[64];

	out[0] = 0;

	sprintf( key, "cl_bp%d_%s", bag, suffix );

	cvar_t *cv = gEngfuncs.pfnGetCvarPointer( key );

	if( ( !cv || !cv->string[0] || !strcmp( cv->string, "none" ) ) && !strcmp( suffix, "knife" ) )
	{
		sprintf( out, "gfx/vgui/weaponbuy/weapon_knife.tga" );
		return;
	}

	if( !cv || !cv->string[0] || !strcmp( cv->string, "none" ) )
		return;

	sprintf( out, "gfx/vgui/weaponbuy/%s.tga", cv->string );
}

static void BagCommit( int bag );
static void BagClose( void );

// 面板期间：只留 CLIENT 按钮能用，陀螺仪临时关掉（等于这段时间玩家点不了别的）
static void BagLockInput( void )
{
	cvar_t *gyro = gEngfuncs.pfnGetCvarPointer( "gyro_enable" );

	if( gyro && gyro->string[0] && strcmp( gyro->string, "0" ) )
	{
		strncpy( s_szGyroSaved, gyro->string, sizeof( s_szGyroSaved ) - 1 );
		s_szGyroSaved[sizeof( s_szGyroSaved ) - 1] = 0;
	}

	gEngfuncs.pfnClientCmd( "touch_setclientonly 1\n" );
	gEngfuncs.pfnClientCmd( "gyro_enable 0\n" );
}

// 收面板：解锁输入，把陀螺仪还给玩家
static void BagClose( void )
{
	if( !s_bOpen )
		return;

	s_bOpen = false;
	s_iHoverBag = 0;
	s_iFinger = -1;
	s_iLastTap = 0;

	gEngfuncs.pfnClientCmd( "touch_setclientonly 0\n" );

	char buf[64];
	sprintf( buf, "gyro_enable %s\n", s_szGyroSaved );
	gEngfuncs.pfnClientCmd( buf );
}

// ——————————————————————————————————————————————
//  坐标命中：直接吃 IN_ClientTouchEvent，手指滑过哪个号就跟到哪个号
// ——————————————————————————————————————————————
// 返回 1~7 = 命中某个背包号，-1 = 命中取消，0 = 没命中
static int BagHitTest( float x, float y )
{
	float px, py, pw, ph = 0.0f;
	float ppw, pph;

	BagLayout( &px, &py, &ppw, &pph );
	pw = ppw;
	ph = pph;

	float k = pw / BAG_SRC;

	// 取消：优先判（它与按钮区不重叠，但先判更稳）
	if( x >= px + CANCEL_X1 * k && x <= px + CANCEL_X2 * k &&
	    y >= py + CANCEL_Y1 * k && y <= py + CANCEL_Y2 * k )
		return -1;

	if( y < py + BTN_Y1 * k || y > py + BTN_Y2 * k )
		return 0;

	for( int i = 0; i < 7; i++ )
	{
		float x1 = px + ( BTN_X0 + BTN_STEP * i ) * k;
		float x2 = x1 + BTN_W * k;

		if( x >= x1 && x <= x2 )
			return i + 1;
	}

	return 0;
}

// 手指按下/滑动时更新预览（不闪回当前背包）
static void BagSetPreview( int n )
{
	if( n < 1 || n > 7 )
		return;

	s_iHoverBag = n;
}

// 由 IN_ClientTouchEvent 直接调用：面板开着时独占触摸
// 面板是否开着（准心 / indicator 系列 / 其余 HUD 元素据此整体让位）
extern "C" int HUD_BagIsOpen( void )
{
	return s_bOpen ? 1 : 0;
}

extern "C" int HUD_BagTouchEvent( int type, int fingerID, float nx, float ny )
{
	if( !s_bOpen )
		return 0;

	float x = nx * (float)ScreenWidth;
	float y = ny * (float)ScreenHeight;

	if( type == event_down )
	{
		if( s_iFinger >= 0 && s_iFinger != fingerID )
			return 1;					// 面板只吃一根手指

		s_iFinger = fingerID;

		int hit = BagHitTest( x, y );

		if( hit == -1 )
		{
			BagClose();
			return 1;
		}

		if( hit > 0 )
		{
			float t = gEngfuncs.GetClientTime();

			// 同一个号 0.35s 内第二下 = 双击，切换出战背包
			if( s_iLastTap == hit && ( t - s_flLastTap ) < 0.35f )
			{
				BagCommit( hit );
				s_iLastTap = 0;
			}
			else
			{
				BagSetPreview( hit );
				s_iLastTap = hit;
				s_flLastTap = t;
			}
		}

		return 1;
	}

	if( type == event_up )
	{
		if( s_iFinger == fingerID )
			s_iFinger = -1;

		// 松手不再回退到当前背包：停在最后滑到的那个包
		return 1;
	}

	// event_motion：手指在按钮排上滑动，一路跟着换预览
	if( s_iFinger == fingerID )
	{
		int hit = BagHitTest( x, y );

		if( hit > 0 )
			BagSetPreview( hit );
	}

	return 1;
}

// ——————————————————————————————————————————————
//  每帧绘制
// ——————————————————————————————————————————————
static void BagDrawPanel( void )
{
	float px, py, pw, ph;
	BagLayout( &px, &py, &pw, &ph );

	float k = pw / BAG_SRC;
	float ky = ph / BAG_SRC;

	// 底图
	BagDraw( BagTex( BAG_TEX_BG ), px, py, px + pw, py + ph );

	// 7 个背包号：默认 / 悬停 / 当前出战 三套贴图
	int iPreview = s_iHoverBag ? s_iHoverBag : s_iSelBag;

	for( int i = 0; i < 7; i++ )
	{
		int n = i + 1;
		char path[64];

		if( n == iPreview )
			sprintf( path, "gfx/vgui/bag2/f%d.tga", n );
		else if( n == s_iSelBag )
			sprintf( path, "gfx/vgui/bag2/s%d.tga", n );
		else
			sprintf( path, "gfx/vgui/bag2/n%d.tga", n );

		BagDraw( BagTex( path ),
			px + ( BTN_X0 + BTN_STEP * i ) * k, py + BTN_Y1 * ky,
			px + ( BTN_X0 + BTN_STEP * i + BTN_W ) * k, py + BTN_Y2 * ky );
	}

	// 预览背包的武器 tga
	for( int i = 0; i < BAG_SLOT_COUNT; i++ )
	{
		char icon[160];

		BagSlotIcon( iPreview, kBagSlots[i].suffix, icon, sizeof( icon ) );
		if( !icon[0] )
			continue;

		SharedTexture *pT = BagTex( icon );
		if( !pT || !(*pT) || !(*pT)->valid() )
			continue;

		float bx = px + kBagSlots[i].x1 * k;
		float by = py + kBagSlots[i].y1 * ky;
		float bw = ( kBagSlots[i].x2 - kBagSlots[i].x1 ) * k;
		float bh = ( kBagSlots[i].y2 - kBagSlots[i].y1 ) * ky;

		float iw = (float)(*pT)->w();
		float ih = (float)(*pT)->h();

		if( iw <= 0.0f || ih <= 0.0f )
			continue;

		// 等比缩放塞进槽框（留 6px 内边）
		float mx = bw - 6.0f;
		float my = bh - 6.0f;
		float s = 1.0f;

		if( mx > 0.0f && my > 0.0f )
		{
			float sx = mx / iw;
			float sy = my / ih;
			s = ( sy < sx ) ? sy : sx;
		}

		float dw = iw * s;
		float dh = ih * s;
		float dx = bx + ( bw - dw ) * 0.5f;
		float dy = by + ( bh - dh ) * 0.5f;

		BagDraw( pT, dx, dy, dx + dw, dy + dh );
	}

	// 取消
	BagDraw( BagTex( BAG_TEX_CANCEL ),
		px + CANCEL_X1 * k, py + CANCEL_Y1 * ky,
		px + CANCEL_X2 * k, py + CANCEL_Y2 * ky );
}

// ——————————————————————————————————————————————
//  命令
// ——————————————————————————————————————————————
static void BagCommit( int bag )
{
	char buf[64];

	sprintf( buf, "loadout_bp %d\n", bag );
	gEngfuncs.pfnClientCmd( buf );

	s_iSelBag = bag;
	s_iHoverBag = 0;
	s_iLastTap = 0;

	// 双击切换完直接收面板（CF 的手感：切完就回到战斗）
	BagClose();
}

static void BagMenu_f( void )
{
	int bag = ( gEngfuncs.Cmd_Argc() > 1 ) ? atoi( gEngfuncs.Cmd_Argv( 1 ) ) : 0;

	if( bag < 1 || bag > 7 )
		bag = BagActiveBag();

	BagTexReset();

	if( s_bOpen )
	{
		// 已经开着：只更新状态，不重建点击区
		s_iSelBag = bag;
		s_iHoverBag = 0;
		return;
	}

	s_iSelBag = bag;
	s_iHoverBag = 0;
	s_iLastTap = 0;
	s_bOpen = true;

	BagLockInput();
	s_iFinger = -1;
	gEngfuncs.pfnClientCmd( "touch_setclientonly 1\n" );
}

static void BagClose_f( void )
{
	BagClose();
}

// 每帧：画面板；玩家死了自动收
void HUD_BagFrame( void )
{
	if( gHUD.m_Health.m_iHealth <= 0 )
	{
		BagClose();
		return;
	}

	if( !s_bOpen )
		return;

	s_iSelBag = BagActiveBag();		// 服务端可能改过，跟着同步
	BagDrawPanel();
}

void HUD_BagInit( void )
{
	gEngfuncs.pfnRegisterVariable( "cl_bag_dy", "6", FCVAR_ARCHIVE );	// 背包面板竖直偏移（屏高百分比）
	gEngfuncs.pfnAddCommand( "bag_menu", BagMenu_f );
	gEngfuncs.pfnAddCommand( "bag_close", BagClose_f );
	gEngfuncs.pfnAddCommand( "bag_end", BagClose_f );
}
