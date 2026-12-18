/*
cjkfont.c - 运行时 TrueType 中文字体渲染

引擎 bitmap 字体（fonts.wad / font%i）只有 256 个字形，中文 UTF-8 到
Con_UtfProcessChar 里一律返回 '?'。这里把 pak 内的
resource/font/df_gb_y9.ttf 用 stb_truetype 按需栅格化到一张 RGBA 图集，
给 HUD 文本（聊天/提示/状态栏）提供 CJK 绘制与测量。
*/
#include <stdio.h>
#include <stdlib.h>
#include "common.h"
#include "client.h"
#include "gl_local.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define CJK_ATLAS_W 1024
#define CJK_ATLAS_H 1024
#define CJK_MAX_GLYPHS 4096

typedef struct
{
	int		cp;
	int		x, y, w, h;	// 图集内位置/尺寸
	int		xoff, yoff;	// 相对基线的偏移（stb 约定，yoff 向上为负）
	float	adv;			// 像素步进
	int		u0, v0, u1, v1;	// 归一化 uv（千分比，用时再除）
} cjkGlyph_t;

static stbtt_fontinfo	s_font;
static byte			*s_fontData = NULL;
static int				s_fontOK = -1;	// -1 未尝试 0 失败 1 成功

static byte			*s_atlas = NULL;		// RGBA
static int				s_atlasTex = 0;
static int				s_shelfX, s_shelfY, s_shelfH;
static int				s_curPx = 0;			// 当前栅格化像素高度
static float			s_scale = 1.0f;
static float			s_ascPx = 1.0f;
static qboolean			s_dirty = false;

static cjkGlyph_t		s_glyphs[CJK_MAX_GLYPHS];
static int				s_numGlyphs = 0;

static void CJK_ResetAtlas( void )
{
	s_numGlyphs = 0;
	s_shelfX = s_shelfY = s_shelfH = 0;

	if( s_atlas )
		Q_memset( s_atlas, 0, CJK_ATLAS_W * CJK_ATLAS_H * 4 );

	s_dirty = true;
}

static qboolean CJK_Load( void )
{
	fs_offset_t	size = 0;

	if( s_fontOK >= 0 )
		return s_fontOK == 1;

	s_fontOK = 0;

	s_fontData = FS_LoadFile( "resource/font/df_gb_y9.ttf", &size, false );

	if( !s_fontData || size <= 0 )
	{
		// 回落：文件系统里找不到就试设备字体目录
		FILE *f = fopen( "/Library/Fonts/df_gb_y9.ttf", "rb" );
		if( f )
		{
			fseek( f, 0, SEEK_END );
			size = ftell( f );
			fseek( f, 0, SEEK_SET );
			s_fontData = malloc( size );
			if( s_fontData ) fread( s_fontData, 1, size, f );
			fclose( f );
		}
	}

	if( !s_fontData || size <= 0 )
	{
		MsgDev( D_ERROR, "CJK font: cannot load resource/font/df_gb_y9.ttf\n" );
		return false;
	}

	if( !stbtt_InitFont( &s_font, s_fontData, stbtt_GetFontOffsetForIndex( s_fontData, 0 ) ))
	{
		MsgDev( D_ERROR, "CJK font: stbtt_InitFont failed\n" );
		return false;
	}

	s_fontOK = 1;
	return true;
}

qboolean CJK_Available( void )
{
	// 官方源码行为：引擎只有 256 字形 bitmap 字体，UTF-8 中文一律被 Con_UtfProcessChar
	// 折成 '?'。这里保持官方语义，不再启用 TrueType 中文图集（地图内中文=问号）
	return false;
}

qboolean CJK_NeedsTTF( const char *str )
{
	if( !str ) return false;
	for( ; *str; str++ )
		if( (unsigned char)*str >= 0x80 )
			return true;
	return false;
}

static void CJK_SetupSize( int px )
{
	int		asc, desc, gap;

	px = bound( 12, px, 96 );

	if( px == s_curPx && s_scale > 0.0f )
		return;

	s_curPx = px;
	s_scale = stbtt_ScaleForPixelHeight( &s_font, (float)px );
	stbtt_GetFontVMetrics( &s_font, &asc, &desc, &gap );
	s_ascPx = asc * s_scale;

	CJK_ResetAtlas();
}

static const cjkGlyph_t *CJK_GetGlyph( int cp )
{
	int		i, slot;

	// 线性探测
	for( i = 0; i < 64; i++ )
	{
		slot = ( cp * 31 + i ) % CJK_MAX_GLYPHS;
		if( s_glyphs[slot].cp == cp )
			return &s_glyphs[slot];
		if( s_glyphs[slot].cp == 0 )
			break;
	}

	// 没有：栅格化并放进图集
	{
		int		g, adv, lsb, x0, y0, x1, y1, w, h, xx = 0, yy = 0;
		byte	*bmp = NULL;
		cjkGlyph_t *out = NULL;

		g = stbtt_FindGlyphIndex( &s_font, cp );

		if( g == 0 && cp != 32 )
			g = stbtt_FindGlyphIndex( &s_font, 0x3F );	// 缺字用问号兜底

		stbtt_GetGlyphHMetrics( &s_font, g, &adv, &lsb );
		stbtt_GetGlyphBitmapBox( &s_font, g, s_scale, s_scale, &x0, &y0, &x1, &y1 );

		w = x1 - x0;
		h = y1 - y0;

		if( w > 0 && h > 0 )
		{
			if( s_shelfX + w + 1 > CJK_ATLAS_W )
			{
				s_shelfX = 0;
				s_shelfY += s_shelfH + 1;
				s_shelfH = 0;
			}

			if( s_shelfY + h + 1 > CJK_ATLAS_H )
				return NULL;	// 图集满了，这一帧先不画

			xx = s_shelfX;
			yy = s_shelfY;

			bmp = malloc( w * h );
			if( !bmp ) return NULL;

			stbtt_MakeGlyphBitmap( &s_font, bmp, w, h, w, s_scale, s_scale, g );

			// 写进 RGBA 图集：白字 + alpha 覆盖
			for( int row = 0; row < h; row++ )
			{
				byte *dst = s_atlas + (( yy + row ) * CJK_ATLAS_W + xx ) * 4;

				for( int col = 0; col < w; col++ )
				{
					byte a = bmp[row * w + col];
					dst[col * 4 + 0] = 255;
					dst[col * 4 + 1] = 255;
					dst[col * 4 + 2] = 255;
					dst[col * 4 + 3] = a;
				}
			}

			free( bmp );

			s_shelfX += w + 1;
			if( h > s_shelfH ) s_shelfH = h;
			s_dirty = true;
		}

		// 找到空槽
		for( i = 0; i < 64; i++ )
		{
			slot = ( cp * 31 + i ) % CJK_MAX_GLYPHS;
			if( s_glyphs[slot].cp == 0 || s_glyphs[slot].cp == cp )
			{
				out = &s_glyphs[slot];
				break;
			}
		}

		if( !out )
			return NULL;

		out->cp = cp;
		out->x = xx;
		out->y = yy;
		out->w = w;
		out->h = h;
		out->xoff = x0;
		out->yoff = y0;
		out->adv = adv * s_scale;
		out->u0 = xx;
		out->v0 = yy;
		out->u1 = xx + w;
		out->v1 = yy + h;

		if( out->cp ) s_numGlyphs++;
		return out;
	}
}

static int CJK_UTF8Next( const char **p )
{
	const char	*s = *p;
	int			cp;

	if( ( s[0] & 0x80 ) == 0 )
	{
		cp = s[0];
		*p += 1;
		return cp;
	}

	if(( s[0] & 0xE0 ) == 0xC0 && s[1] )
	{
		cp = (( s[0] & 0x1F ) << 6 ) | ( s[1] & 0x3F );
		*p += 2;
		return cp;
	}

	if(( s[0] & 0xF0 ) == 0xE0 && s[1] && s[2] )
	{
		cp = (( s[0] & 0x0F ) << 12 ) | (( s[1] & 0x3F ) << 6 ) | ( s[2] & 0x3F );
		*p += 3;
		return cp;
	}

	if(( s[0] & 0xF8 ) == 0xF0 && s[1] && s[2] && s[3] )
	{
		cp = (( s[0] & 0x07 ) << 18 ) | (( s[1] & 0x3F ) << 12 ) | (( s[2] & 0x3F ) << 6 ) | ( s[3] & 0x3F );
		*p += 4;
		return cp;
	}

	*p += 1;
	return '?';
}

static void CJK_Upload( void )
{
	if( !s_dirty || !s_atlasTex || !s_atlas )
		return;

	GL_Bind( XASH_TEXTURE0, s_atlasTex );
	pglTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, CJK_ATLAS_W, CJK_ATLAS_H,
		GL_RGBA, GL_UNSIGNED_BYTE, s_atlas );
	s_dirty = false;
}

static qboolean CJK_EnsureAtlas( int px )
{
	if( !CJK_Load() )
		return false;

	CJK_SetupSize( px );

	if( !s_atlas )
	{
		s_atlas = malloc( CJK_ATLAS_W * CJK_ATLAS_H * 4 );
		if( !s_atlas ) return false;
		Q_memset( s_atlas, 0, CJK_ATLAS_W * CJK_ATLAS_H * 4 );
	}

	if( !s_atlasTex )
	{
		s_atlasTex = GL_CreateTexture( "cjkfont_atlas", CJK_ATLAS_W, CJK_ATLAS_H,
			s_atlas, TF_IMAGE | TF_HAS_ALPHA );
		if( !s_atlasTex ) return false;
		s_dirty = true;
	}

	return true;
}

int CJK_StringLen( const char *str, int cellH )
{
	int				width = 0;
	const char		*p;

	if( !str || !*str )
		return 0;

	if( !CJK_EnsureAtlas( cellH * 0.95f + 2.0f ))
		return 0;

	for( p = str; *p; )
	{
		int				cp = CJK_UTF8Next( &p );
		const cjkGlyph_t *gl;

		if( cp < 32 )
			continue;

		gl = CJK_GetGlyph( cp );
		if( gl ) width += (int)( gl->adv + 0.5f );
	}

	return width;
}

int CJK_DrawString( int x, int y, const char *str, const byte *color, int cellH )
{
	int				startX = x;
	int				baseline;
	const char		*p;

	if( !str || !*str )
		return 0;

	if( !CJK_EnsureAtlas( cellH * 0.95f + 2.0f ))
		return 0;

	baseline = y + (int)( s_ascPx + 0.5f );
	if( baseline > y + cellH ) baseline = y + cellH - 1;

	GL_SetRenderMode( kRenderTransTexture );

	if( color )
		pglColor4ubv( color );
	else
		pglColor4ub( 255, 255, 255, 255 );

	for( p = str; *p; )
	{
		int				cp = CJK_UTF8Next( &p );
		const cjkGlyph_t *gl;

		if( cp == '\n' )
			break;
		if( cp < 32 )
			continue;

		gl = CJK_GetGlyph( cp );
		if( !gl )
			continue;

		if( gl->w > 0 && gl->h > 0 )
		{
			R_DrawStretchPic((float)( x + gl->xoff ), (float)( baseline + gl->yoff ),
				(float)gl->w, (float)gl->h,
				(float)gl->u0 / CJK_ATLAS_W, (float)gl->v0 / CJK_ATLAS_H,
				(float)gl->u1 / CJK_ATLAS_W, (float)gl->v1 / CJK_ATLAS_H, s_atlasTex );
		}

		x += (int)( gl->adv + 0.5f );
	}

	pglColor4ub( 255, 255, 255, 255 );

	CJK_Upload();

	return x - startX;
}
