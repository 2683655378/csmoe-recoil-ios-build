#include "stdio.h"
#include "stdlib.h"
#include "math.h"
#include <string.h>

#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "triangleapi.h"
#include "r_texture.h"
#include "healthavatar.h"

// 左下角角色头像：不再用旧的 gfx/vgui/avatar/{gr,bl}/{male,female}_{fg,hp}.tga，
// 改成 ICON 包里的一人一套：
//   男（SAS）   : HP_FLINE_SAS（线稿）    + HP_FBGEFFECT_SAS（填充剪影）
//   女（WOMAN） : HP_FLINE_WOMAN（线稿） + HP_FBGEFFECT_WOMAN（填充剪影）
// 性别看本地玩家模型（含 ulp = 女），阵营不再参与选图 —— 保卫/潜伏共用同一套。
//
// 画法沿用逆向结论：先按血量百分比从底部往上填填充层（按档位染色），
// 再整块盖线稿（纯白、不裁不染）。两张图都是 128×128 同画布、包围盒几乎重合，
// 只需极小内缩就能保证颜色不溢到白线外。

#define AVATAR_W CF_HUD_AVATAR_W	// 与 gfx/vgui/armor_bg、health_bg 同宽

struct AvPair
{
	UniqueTexture fg;
	UniqueTexture hp;

	// 每张图 alpha 包围盒换算成的 UV（0~1，v=0 在图片顶部）
	float fu0, fu1, fv0, fv1;
	float hu0, hu1, hv0, hv1;

	bool loaded;

	AvPair() : loaded( false ), fu0( 0 ), fu1( 1 ), fv0( 0 ), fv1( 1 ),
		hu0( 0 ), hu1( 1 ), hv0( 0 ), hv1( 1 ) {}
};

static AvPair s_sas, s_woman;

static void LoadPair( AvPair &p, const char *fgPath, const char *hpPath,
	float fu0, float fu1, float fv0, float fv1,
	float hu0, float hu1, float hv0, float hv1 )
{
	if( p.loaded )
		return;

	R_InitTexture( p.fg, fgPath );
	R_InitTexture( p.hp, hpPath );

	p.fu0 = fu0, p.fu1 = fu1, p.fv0 = fv0, p.fv1 = fv1;
	p.hu0 = hu0, p.hu1 = hu1, p.hv0 = hv0, p.hv1 = hv1;
	p.loaded = true;
}

static AvPair &PickPair( bool bFemale )
{
	// 包围盒取自对两张 tga alpha 通道的实测（128×128 画布）
	if( bFemale )
	{
		LoadPair( s_woman, "gfx/vgui/avatar/HP_FLINE_WOMAN", "gfx/vgui/avatar/HP_FBGEFFECT_WOMAN",
			0.070f, 0.898f, 0.094f, 0.672f, 0.070f, 0.898f, 0.094f, 0.664f );
		return s_woman;
	}

	LoadPair( s_sas, "gfx/vgui/avatar/HP_FLINE_SAS", "gfx/vgui/avatar/HP_FBGEFFECT_SAS",
		0.109f, 0.805f, 0.070f, 0.641f, 0.109f, 0.805f, 0.070f, 0.633f );
	return s_sas;
}

// 本地玩家性别：和服务端投掷物喊话同一套判定（模型名含 ulp 才是女）
static bool AvatarLocalIsFemale( void )
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	if( lp && lp->index > 0 && lp->index < MAX_PLAYERS )
	{
		const char *mdl = gEngfuncs.PlayerInfo_ValueForKey( lp->index, "model" );

		if( mdl && mdl[0] )
		{
			char low[96];
			int i = 0;

			for( ; mdl[i] && i < (int)sizeof( low ) - 1; i++ )
				low[i] = ( mdl[i] >= 'A' && mdl[i] <= 'Z' ) ? (char)( mdl[i] + 32 ) : mdl[i];

			low[i] = 0;
			return strstr( low, "ulp" ) ? true : false;
		}
	}

	const char *sel = CVAR_GET_STRING( "cl_character" );

	if( !sel || !sel[0] )
		return false;

	return strstr( sel, "ULP" ) || strstr( sel, "ulp" );
}

// 血量颜色：按「占最大血量的百分比」分三档（绿 / 橙 / 红）
//   ≥50%  绿(50,200,50)
//   20~49% 橙(200,100,5)
//   <20%  红(200,0,0)
static void AvatarHealthColor( float flPercent, int &r, int &g, int &b )
{
	if( flPercent >= 50.0f )		r = 50,  g = 200, b = 50;
	else if( flPercent >= 20.0f )	r = 200, g = 100, b = 5;
	else							r = 200, g = 0,   b = 0;

	// 原色偏荧光，整体压暗到 62%，贴合 CF 实机那种暗一档的填色
	const float flDim = 0.62f;

	r = ( int )( r * flDim );
	g = ( int )( g * flDim );
	b = ( int )( b * flDim );
}

// 带 UV 的贴图画法（hp 剪影要裁下半段，包围盒 UV 也要跟着缩）
static void DrawQuadUV( const UniqueTexture &tex, float x1, float y1, float x2, float y2,
	float u0, float v0, float u1, float v1, int r, int g, int b, int a )
{
	if( !tex )
		return;

	const float s = gHUD.m_flScale;

	x1 *= s, y1 *= s, x2 *= s, y2 *= s;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->Color4f( r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f );
	tex->Bind();

	gEngfuncs.pTriAPI->Begin( TRI_QUADS );

	gEngfuncs.pTriAPI->TexCoord2f( u0, v0 );
	gEngfuncs.pTriAPI->Vertex3f( x1, y1, 0 );
	gEngfuncs.pTriAPI->TexCoord2f( u0, v1 );
	gEngfuncs.pTriAPI->Vertex3f( x1, y2, 0 );
	gEngfuncs.pTriAPI->TexCoord2f( u1, v1 );
	gEngfuncs.pTriAPI->Vertex3f( x2, y2, 0 );
	gEngfuncs.pTriAPI->TexCoord2f( u1, v0 );
	gEngfuncs.pTriAPI->Vertex3f( x2, y1, 0 );

	gEngfuncs.pTriAPI->End();
}

int CfHudPanelX( void )
{
	// 横条左边缘 = 头像右边 + CF_HUD_PANEL_SHIFT（当前 -8：比贴边时再左移 16px）
	return ( int )( CF_HUD_AVATAR_X() + CF_HUD_AVATAR_W + CF_HUD_PANEL_SHIFT );
}

void HudDrawCfAvatar( int iHealth, int iMaxHealth )
{
	if( iHealth < 1 )
		return;

	// 观战/自由视角不画（安卓里 gHUD+0x74e8 >= 0 直接早退）
	if( g_iUser1 != 0 )
		return;

	if( iMaxHealth <= 0 )
		iMaxHealth = 100;

	const bool bFemale = AvatarLocalIsFemale();
	AvPair &p = PickPair( bFemale );	// 阵营不参与选图：男女各一套，保卫/潜伏共用

	if( !p.fg && !p.hp )
		return;

	// 左下角布局（对齐 CF 安卓版：头像贴屏幕左边，AC/HP 两条横条排它右侧）：
	//   HP：x = CfHudPanelX(), y = ScreenHeight-30-12, 160×30
	//   AC：同一列，再往上 30+6
	// 头像底边与 HP 横条底边齐平，高度比两条横条都高
	float x1 = CF_HUD_AVATAR_X();
	float x2 = x1 + AVATAR_W;
	float y2 = ( float )ScreenHeight + 4.0f;	// 再下移：底部压到屏幕下沿外 4px，横条不动

	// 高度按图片实际内容比例算，避免把人物拉成方块
	const float flContentRatio = ( p.fv1 - p.fv0 ) / ( p.fu1 - p.fu0 );
	float y1 = y2 - AVATAR_W * flContentRatio;

	if( y1 < 0.0f )
	{
		y1 = 0.0f;
		y2 = y1 + AVATAR_W * flContentRatio;
	}

	// 1) hp 剪影：按血量百分比从底部往上填，颜色按档位
	{
		float f = ( float )iHealth / ( float )iMaxHealth;
		if( f > 1.0f ) f = 1.0f;
		if( f < 0.0f ) f = 0.0f;

		// 最低血量不再缩到 1~2px：参照 CF 实机（HP 1 时底部还剩一条红色底带），
		// 把可见填充钳在头像高度的 17%（实测参考图红带 25px / 头像 148px）
		if( f > 0.0f )
		{
			const float flMin = 0.17f;
			if( f < flMin ) f = flMin;
		}

		// 填充层和线稿层画布/包围盒几乎一致，只留极小的内缩，防止边缘颜色溢出
		const float flInX = AVATAR_W * 0.010f;
		const float flInY = ( y2 - y1 ) * 0.008f;

		const float hpX1 = x1 + flInX;
		const float hpX2 = x2 - flInX;
		const float hpY2 = y2 - flInY;
		const float hpTop = hpY2 - ( hpY2 - ( y1 + flInY ) ) * f;

		const float flV0 = p.hv1 - ( p.hv1 - p.hv0 ) * f;	// 只取剪影的下半段

		int r, g, b;
		const float flPercent = f * 100.0f;
		AvatarHealthColor( flPercent, r, g, b );	// 按最大血量百分比取色

		// 填充层整体不要全不透，压一档更接近实机观感
		int a = 225;

		// 红色档（<20%）：填充像呼吸灯一样明暗闪动，提示低血量
		if( flPercent < 20.0f )
		{
			// 周期约 0.7 秒，透明度在 60~225 之间往返
			const float flPhase = ( float )gHUD.m_flTime * 6.2831853f / 0.7f;	// 2π/T
			const float flWave = 0.5f + 0.5f * sinf( flPhase );

			a = ( int )( 60.0f + ( 225.0f - 60.0f ) * flWave );
		}

		DrawQuadUV( p.hp, hpX1, hpTop, hpX2, hpY2, p.hu0, flV0, p.hu1, p.hv1, r, g, b, a );
	}

	// 2) fg 线稿：整块盖上去，纯白，不裁不染
	if( p.fg )
		DrawQuadUV( p.fg, x1, y1, x2, y2, p.fu0, p.fv0, p.fu1, p.fv1, 255, 255, 255, 255 );
}
