/*
StbFont.cpp -- stb_truetype font renderer
Copyright (C) 2017 a1batross

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/
#if defined(MAINUI_USE_STB)
#include <stdarg.h>

#ifndef _WIN32
#include <stdint.h>
#include <unistd.h>
#endif

#include "FontManager.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

#include "StbFont.h"

#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

#include "Utils.h"
#include "enginecallback_menu.h"
#include "BMPUtils.h"

bool ABCCacheLessFunc( const abc_t &a, const abc_t &b )
{
	return a.ch < b.ch;
}

CStbFont::CStbFont() : CBaseFont(),
	m_ABCCache(0, 0, ABCCacheLessFunc), m_szRealFontFile(), m_pFontData( NULL )
{
}

CStbFont::~CStbFont()
{
	delete [] m_pFontData;
}

bool CStbFont::FindFontDataFile(const char *name, int tall, int weight, int flags, char *dataFile, int dataFileChars)
{
#if defined(__ANDROID__)
	const char *fontFileName, *fontFileNamePost = NULL;

	// Silly code to load fonts on Android.
	// TODO: Find a way to find fonts on Android
	if( !strcmp( name, "Roboto" ) || !strcmp( name, "RobotoCondensed" ) )
	{
		fontFileName = name;
		if( weight > 500 )
		{
			if( flags & FONT_ITALIC )
				fontFileNamePost = "BoldItalic";
			else
				fontFileNamePost = "Bold";
		}
		else if( weight < 400 )
		{
			if( flags & FONT_ITALIC )
				fontFileNamePost = "LightItalic";
			else
				fontFileNamePost = "Light";
		}
		else
		{
			if( flags & FONT_ITALIC )
				fontFileNamePost = "Italic";
			else
				fontFileNamePost = "Regular";
		}
	}
	else // DroidSans
	{
		fontFileName = "DroidSans";
		if( weight > 500 )
			fontFileNamePost = "Bold";
	}

	if( fontFileNamePost )
		snprintf( dataFile, dataFileChars, "/system/fonts/%s-%s.ttf", fontFileName, fontFileNamePost );
	else
		snprintf( dataFile, dataFileChars, "/system/fonts/%s.ttf", fontFileName );

	if( access( dataFile, R_OK ) != 0 )
	{
		fontFileNamePost = NULL;
		// fallback to droid sans, if requested font is not droid sans
		if( strcmp( name, "DroidSans" ) )
		{
			fontFileName = "DroidSans";
			if( weight > 500 )
				fontFileNamePost = "Bold";

			if( fontFileNamePost )
				snprintf( dataFile, dataFileChars, "/system/fonts/%s-%s.ttf", fontFileName, fontFileNamePost );
			else
				snprintf( dataFile, dataFileChars, "/system/fonts/%s.ttf", fontFileName );

			if( access( dataFile, R_OK ) != 0 )
			{
				return false; // can't even fallback to droid sans
			}
		}
		else
		{
			return false; // can't even fallback to droid sans
		}
	}

	return true;
#elif defined __linux__ // call fontconfig
	char cmd[256];
	int len = 0;
	FILE *fp;

	len = snprintf( cmd, sizeof( cmd ) - len, "fc-match -f %%{file} \"%s\"", name );
	if( flags & FONT_ITALIC )
		len += snprintf( cmd + len, sizeof( cmd ) - len, ":style=Italic" );

	if( weight > 500 )
		len += snprintf( cmd + len, sizeof( cmd ) - len, ":weight=%d", weight );

	cmd[len] = 0;

	if( (fp = popen( cmd, "r") ) == NULL )
	{
		Con_DPrintf( "fontconfig: Error opening pipe!\n" );
		return false;
	}

	fgets( dataFile, dataFileChars, fp );

	if( pclose(fp) )
	{
		Con_DPrintf( "fontconfig: Command not found or exited with error status\n" );
        return false;
    }

	Con_DPrintf( "fontconfig: %s -> %s\n", name, dataFile );

	// fallback with empty fontname if font not found
	if( strlen( dataFile ) < 2 )
	{
		if( name[0] )
			return FindFontDataFile( "", tall, weight, flags, dataFile, dataFileChars );
		else
			return false;
	}

	return true;
#elif defined(__APPLE__)
	// iOS 上没有 /Library/Fonts：用官方默认的 DroidSans（随包内置在 pak 里，
	// resource/font/DroidSans.ttf），菜单/提示一律走官方英文字体
	{
		static int s_iBundledFont = -1;		// -1 未知 / 1 有 / 0 没有
		if( s_iBundledFont < 0 )
		{
			int len = 0;
			byte *buf = EngFuncs::COM_LoadFile( "resource/font/DroidSans.ttf", &len );
			s_iBundledFont = ( buf && len > 0 ) ? 1 : 0;
			if( buf ) EngFuncs::COM_FreeFile( buf );
		}

		if( s_iBundledFont == 1 )
		{
			Q_strncpy( dataFile, "resource/font/DroidSans.ttf", dataFileChars );
			return true;
		}
	}

	const char *fontFileName, *fontFileNamePost = NULL;

	// Silly code to load fonts on OSX.
	// TODO: Find a way to find fonts on OSX
	if( !strcmp( name, "Trebuchet MS" ) )
	{
		fontFileName = name;
		if( weight > 500 )
		{
			if( flags & FONT_ITALIC )
				fontFileNamePost = "Bold Italic";
			else
				fontFileNamePost = "Bold";
		}
		else
		{
			if( flags & FONT_ITALIC )
				fontFileNamePost = "Italic";
		}
	}
	else // DroidSans
	{
		fontFileName = "Tahoma";
		if( weight > 500 )
			fontFileNamePost = "Bold";
	}

	if( fontFileNamePost )
		snprintf( dataFile, dataFileChars, "/Library/Fonts/%s %s.ttf", fontFileName, fontFileNamePost );
	else
		snprintf( dataFile, dataFileChars, "/Library/Fonts/%s.ttf", fontFileName );

	if( access( dataFile, R_OK ) != 0 )
	{
		fontFileNamePost = NULL;
		// fallback to Tahoma, if requested font is not droid sans
		if( strcmp( name, "Tahoma" ) )
		{
			fontFileName = "Tahoma";
			if( weight > 500 )
				fontFileNamePost = "Bold";

			if( fontFileNamePost )
				snprintf( dataFile, dataFileChars, "/Library/Fonts/%s %s.ttf", fontFileName, fontFileNamePost );
			else
				snprintf( dataFile, dataFileChars, "/Library/Fonts/%s.ttf", fontFileName );

			if( access( dataFile, R_OK ) != 0 )
			{
				return false; // can't even fallback to Tahoma
			}
		}
		else
		{
			return false; // can't even fallback to Tahoma
		}
	}

	return true;
#elif defined _WIN32
	if( !strcmp( name, "Arial" ) )
		snprintf( dataFile, dataFileChars, "%s\\Fonts\\arial.ttf", getenv( "WINDIR" ) );
	else
		snprintf( dataFile, dataFileChars, "%s\\Fonts\\trebucbd.ttf", getenv( "WINDIR" ) );
	return true;
#else
	// strcpy( dataFile, "/usr/share/fonts/truetype/droid/DroidSans.ttf");
	// return true;
#error "Can't find fonts!"
#endif
}

bool CStbFont::Create(const char *name, int tall, int weight, int blur, float brighten, int outlineSize, int scanlineOffset, float scanlineScale, int flags)
{
	Q_strncpy( m_szName, name, sizeof( m_szName ) );
	m_iTall = tall;
	m_iWeight = weight;
	m_iFlags = flags;

	m_iBlur = blur;
	m_fBrighten = brighten;

	m_iOutlineSize = outlineSize;

	m_iScanlineOffset = scanlineOffset;
	m_fScanlineScale = scanlineScale;


	if( !FindFontDataFile( name, tall, weight, flags, m_szRealFontFile, 4096 ) )
	{
		Con_DPrintf( "Unable to find font named %s\n", name );
		m_szName[0] = 0;
		return false;
	}


	// 字体可能只存在于 pak（resource/font/xxx.ttf）：fopen 打不开就走引擎的文件系统，
	// 读出来的字节同样放进 m_pFontData
	size_t len = 0;
	FILE *fd = fopen( m_szRealFontFile, "r" );

	if( fd )
	{
		fseek( fd, 0, SEEK_END );
		len = (size_t)ftell( fd );
		fseek( fd, 0, SEEK_SET );

		m_pFontData = new byte[len+1];
		size_t red = fread( m_pFontData, 1, len, fd );
		fclose( fd );

		if( red != len )
		{
			Con_DPrintf( "Unable to read font file %s!\n", m_szRealFontFile );
			return false;
		}
		m_pFontData[len] = 0;
	}
	else
	{
		int blen = 0;
		byte *buf = EngFuncs::COM_LoadFile( m_szRealFontFile, &blen );

		if( !buf || blen <= 0 )
		{
			Con_DPrintf( "Unable to open font %s!\n", m_szRealFontFile );
			return false;
		}

		len = (size_t)blen;
		m_pFontData = new byte[len+1];
		memcpy( m_pFontData, buf, len );
		m_pFontData[len] = 0;
		EngFuncs::COM_FreeFile( buf );
	}

	if( !stbtt_InitFont( &m_fontInfo, m_pFontData, 0 ) )
	{
		Con_DPrintf( "Unable to create font %s!\n", m_szRealFontFile );
		m_szName[0] = 0;
		return false;
	}

	// HACKHACK: for some reason size scales between ft2 and stbtt are different
	scale = stbtt_ScaleForPixelHeight(&m_fontInfo, tall + 2);
	int x0, y0, x1, y1;

	stbtt_GetFontVMetrics(&m_fontInfo, &m_iAscent, NULL, NULL );
	m_iAscent *= scale;

	stbtt_GetFontBoundingBox( &m_fontInfo, &x0, &y0, &x1, &y1 );
	m_iHeight = (( y1 - y0 ) * scale); // maybe wrong!
	m_iMaxCharWidth = (( x1 - x0 ) * scale); // maybe wrong!

	return true;
}

void CStbFont::GetCharRGBA(int ch, Point pt, Size sz, unsigned char *rgba, Size &drawSize )
{
	byte *buf, *dst;
	int a, b, c;

	GetCharABCWidths( ch, a, b, c ); // speed up cache

	int bm_top, bm_left, bm_rows, bm_width;

	buf = stbtt_GetCodepointBitmap( &m_fontInfo, scale, scale, ch, &bm_width, &bm_rows, &bm_left, &bm_top );

	// see where we should start rendering
	const int pushDown = m_iAscent + bm_top;
	const int pushLeft = bm_left;

	// set where we start copying from
	int ystart = 0;
	if( pushDown < 0 )
		ystart = -pushDown;

	int xstart = 0;
	if( pushLeft < 0 )
		xstart = -pushLeft;

	int yend = bm_rows;
	if( pushDown + yend > sz.h )
		yend += sz.h - ( pushDown + yend );

	int xend = bm_width;
	if( pushLeft + xend > sz.w )
		xend += sz.w - ( pushLeft + xend );

	buf = &buf[ ystart * bm_width ];
	dst = rgba + 4 * sz.w * ( ystart + pushDown );

	// iterate through copying the generated dib into the texture
	for (int j = ystart; j < yend; j++, dst += 4 * sz.w, buf += bm_width )
	{
		unsigned int *xdst = (unsigned int*)(dst + 4 * ( m_iBlur + m_iOutlineSize ));
		for (int i = xstart; i < xend; i++, xdst++)
		{
			if( buf[i] > 0 )
			{
				// paint white and alpha
				*xdst = PackRGBA( 0xFF, 0xFF, 0xFF, buf[i] );
			}
			else
			{
				// paint black and null alpha
				*xdst = 0;
			}
		}
	}

	drawSize.w = xend - xstart + m_iBlur * 2 + m_iOutlineSize * 2;
	drawSize.h = yend - ystart + m_iBlur * 2 + m_iOutlineSize * 2;

	ApplyBlur( sz, rgba );
	ApplyOutline( Point( xstart, ystart ), sz, rgba );
	ApplyScanline( sz, rgba );
	ApplyStrikeout( sz, rgba );
}

// 汉字 / 全角符号等码位不在预烘图集里（FontManager 只烘 ASCII 33..126 与 0x0400..0x045F），
// 这里在第一次真正画到它时现烘一张小图，塞进 m_glyphs 复用，之后和预烘字走同一套绘制。
int CStbFont::DrawCharacter( int ch, Point pt, int charH, const unsigned int color, bool forceAdditive )
{
	const bool bPrebaked = ( ch >= 33 && ch <= 126 ) || ( ch >= 0x0400 && ch <= 0x045F );

	if( bPrebaked || ch < 0x20 )
		return CBaseFont::DrawCharacter( ch, pt, charH, color, forceAdditive );

	glyph_t find( ch );
	int idx = m_glyphs.Find( find );

	if( !m_glyphs.IsValidIndex( idx ) )
	{
		int a, b, c;
		GetCharABCWidths( ch, a, b, c );

		int h = GetHeight();
		int maxW = GetMaxCharWidth();
		int advW = a + b + c;
		int canvasW = ( advW > maxW ) ? advW : maxW;

		if( canvasW < 4 ) canvasW = 4;
		if( h < 4 ) h = 4;

		Size tempSize( canvasW, h );
		byte *temp = new byte[(size_t)canvasW * h * 4];
		memset( temp, 0, (size_t)canvasW * h * 4 );

		Size drawSize;
		GetCharRGBA( ch, Point( 0, 0 ), tempSize, temp, drawSize );

		if( drawSize.w <= 0 || drawSize.h <= 0 )
		{
			delete [] temp;
			return advW;
		}

		CBMP bmp( drawSize.w, h );
		byte *dst = bmp.GetTextureData();
		bmp_t *hdr = bmp.GetBitmapHdr();

		// BMP 行序自下而上，临时缓冲是自上而下，逐行翻转拷过去
		for( int y = 0; y < h; y++ )
		{
			byte *src = &temp[y * canvasW * 4];
			byte *d = &dst[( h - 1 - y ) * hdr->width * 4];
			memcpy( d, src, drawSize.w * 4 );
		}

		// 名字带上 this 与字号，避免不同字号的同字互相顶掉缓存
		char name[96];
		snprintf( name, sizeof( name ), "*stb_glyph_%p_%d_%d_%x", (void *)this, GetTall(), GetWeight(), ch );

		HIMAGE hImage = EngFuncs::PIC_Load( name, bmp.GetBitmap(), hdr->fileSize, 0 );

		delete [] temp;

		if( !hImage )
			return advW;

		glyph_t glyph;
		glyph.ch = ch;
		glyph.texture = hImage;
		glyph.rect.left = 0;
		glyph.rect.top = 0;
		glyph.rect.right = drawSize.w;
		glyph.rect.bottom = h;
		m_glyphs.Insert( glyph );
	}

	return CBaseFont::DrawCharacter( ch, pt, charH, color, forceAdditive );
}

void CStbFont::GetCharABCWidths(int ch, int &a, int &b, int &c)
{
	abc_t find;
	find.ch = ch;

	unsigned short i = m_ABCCache.Find( find );
	if( i != 65535 && m_ABCCache.IsValidIndex(i) )
	{
		a = m_ABCCache[i].a;
		b = m_ABCCache[i].b;
		c = m_ABCCache[i].c;
		return;
	}

	// not found in cache

	int glyphId = stbtt_FindGlyphIndex( &m_fontInfo, ch );

	int x0, x1;
	int width, horiBearingX, horiAdvance;

	stbtt_GetGlyphBox( &m_fontInfo, glyphId, &x0, NULL, &x1, NULL );
	stbtt_GetCodepointHMetrics( &m_fontInfo, ch, &horiAdvance, &horiBearingX );
	width = x1 - x0;

	find.a = horiBearingX * scale;
	find.b = width * scale;
	find.c = (horiAdvance - horiBearingX - width) * scale;
	
	find.a -= m_iBlur + m_iOutlineSize;
	find.b += m_iBlur + m_iOutlineSize;

	// HACKHACK: stbtt does not support hinting,
	// so we add 1 pixel margin here and stbtt
	// won't look bad on too small screen resolutions
	find.b += 1;

	if( m_iOutlineSize )
	{
		if( find.a < 0 )
			find.a += m_iOutlineSize;

		if( find.c < 0 )
			find.c += m_iOutlineSize;
	}

	a = find.a;
	b = find.b;
	c = find.c;

	m_ABCCache.Insert(find);
}

bool CStbFont::HasChar(int ch) const
{
	return true;
}

#endif // WIN32 && MAINUI_USE_FREETYPE
