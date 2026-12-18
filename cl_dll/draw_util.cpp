/*
draw_util.cpp - Draw Utils
Copyright (C) 2016 a1batross

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software Foundation,
Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

In addition, as a special exception, the author gives permission to
link the code of this program with the Half-Life Game Engine ("HL
Engine") and Modified Game Libraries ("MODs") developed by Valve,
L.L.C ("Valve").  You must obey the GNU General Public License in all
respects for all of the code used other than the HL Engine and MODs
from Valve.  If you modify this file, you may extend this exception
to your version of the file, but you are not obligated to do so.  If
you do not wish to do so, delete this exception statement from your
version.
*/

#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "triangleapi.h"
#include <string.h>

float DrawUtils::color[3];

#define IsColorString( p )	( p && *( p ) == '^' && *(( p ) + 1) && *(( p ) + 1) >= '0' && *(( p ) + 1 ) <= '9' )
#define ColorIndex( c )	((( c ) - '0' ) & 7 )

// console color typeing
static byte g_color_table[][4] =
{
{100, 100, 100, 255},	// should be black, but hud font is additive, so printing black characters is impossible
{255,   0,   0, 255},	// red
{  0, 255,   0, 255},	// green
{255, 255,   0, 255},	// yellow
{  0,   0, 255, 255},	// blue
{  0, 255, 255, 255},	// cyan
{255,   0, 255, 255},	// magenta
{240, 180,  24, 255},	// default color (can be changed by user)
};


float DrawUtils::s_flNumScaleMul = 1.0f;

// HUD 数字改用 gfx/vgui/number/0~9.tga 纹理绘制（不再走 number_0 的 spr 精灵），
// 尺寸由外部传入，因此可以通过 hud_num_scale 整体放大
static void HUD_DrawTgaDigit( int digit, int x, int y, int w, int h, int r, int g, int b )
{
	if( digit < 0 || digit > 9 || w <= 0 || h <= 0 )
		return;

	SharedTexture &tex = gHUD.m_texTgaDigit[digit];

	// CF 数字：始终用 gfx/vgui/number/*.tga（不再受 android_hud 开关影响）
	if( tex && tex->valid() )
	{
		gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
		gEngfuncs.pTriAPI->Color4ub( r, g, b, 255 );
		tex->Bind();
		DrawUtils::Draw2DQuadScaled( x, y, x + w, y + h );
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
		return;
	}

	// 纹理缺失时的回退：仍然用老的 spr 数字
	SPR_Set( gHUD.GetSprite( gHUD.m_HUD_number_0 + digit ), r, g, b );
	SPR_DrawAdditive( 0, x, y, &gHUD.GetSpriteRect( gHUD.m_HUD_number_0 + digit ) );
}

int DrawUtils::DrawHudString( int xpos, int ypos, int iMaxX, const char *str, int r, int g, int b, float scale, bool drawing )
{
	if (!str)
		return 1;

	char *szIt = (char *)str;
	// draw the string until we hit the null character or a newline character
	for ( ; *szIt != 0 && *szIt != '\n'; szIt++ )
	{
		int next = xpos + gHUD.GetCharWidth((unsigned char)*szIt); // variable-width fonts look cool
		if ( next > iMaxX )
			return xpos;

		if ( *szIt == '\\' && *( szIt + 1 ) != '\n' && *( szIt + 1 ) != 0 )
		{
			// an escape character

			switch ( *( ++szIt ) )
			{
			case 'y':
				UnpackRGB( r, g, b, RGB_YELLOWISH );
				continue;
			case 'w':
				r = g = b = 255;
				continue;
			case 'd':
				continue;
			case 'R':
				//if( drawing ) return xpos;
				//return DrawHudStringReverse( iMaxX, ypos, first_xpos, szIt, r, g, b, true ); // set 'drawing' to true, to stop when '\R' is catched
				xpos = iMaxX - gHUD.GetCharWidth('M') * 10;
				++szIt;
			}
		}
		else if( IsColorString( szIt ) )
		{
			szIt++;
			if( gHUD.hud_colored->value )
			{
				r = g_color_table[ColorIndex( *szIt )][0];
				g = g_color_table[ColorIndex( *szIt )][1];
				b = g_color_table[ColorIndex( *szIt )][2];
			}
			continue;
		}

		xpos += TextMessageDrawChar( xpos, ypos, *szIt, r, g, b, scale );
	}

	return xpos;
}


int DrawUtils::DrawHudStringReverse( int xpos, int ypos, int iMinX, const char *szString, int r, int g, int b, float scale, bool drawing )
{
	// iterate throug the string in reverse
	for ( signed int i = strlen( szString ); i >= 0; i-- )
	{
		int next = xpos - gHUD.GetCharWidth((unsigned char)szString[i]); // variable-width fonts look cool
		if ( next < iMinX )
			return xpos;
		xpos = next;

		if ( i > 1 )
		{
			if( szString[i - 1] == '\\' )
			{
				// an escape character

				switch ( szString[i] )
				{
				case 'y':
					UnpackRGB( r, g, b, RGB_YELLOWISH );
					break;
				case 'w':
					r = g = b = 255;
					break;
				case 'R':
				//if( drawing ) return xpos;
				//else return DrawHudString( iMinX, ypos, first_xpos, &szString[i - 1], r, g, b, true ); // set 'drawing' to true, to stop when '\R' is catched
				//xpos = iMinX + gHUD.m_scrinfo.charWidths['M'] * i ;
				case 'd':
					break;
				}
				continue;
			}
			else if( IsColorString( szString - 1 ) )
			{
				if( gHUD.hud_colored->value )
				{
					r = g_color_table[ColorIndex( *szString )][0];
					g = g_color_table[ColorIndex( *szString )][1];
					b = g_color_table[ColorIndex( *szString )][2];
				}
				i--;
				continue;
			}
		}

		TextMessageDrawChar( xpos, ypos, szString[i], r, g, b, scale );
	}

	return xpos;
}

int DrawUtils::DrawHudNumber( int x, int y, int iFlags, int iNumber, int r, int g, int b )
{
	float flScale = ( gHUD.m_numScale && gHUD.m_numScale->value > 0.1f ) ? gHUD.m_numScale->value : 1.0f;
	flScale *= DrawUtils::s_flNumScaleMul;
	wrect_t rcRoot = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 );
	int iWidth = (int)( ( rcRoot.right - rcRoot.left ) * flScale );
	int iHeight = (int)( ( rcRoot.bottom - rcRoot.top ) * flScale );
	int k;

	if ( iNumber > 0 )
	{
		// SPR_Draw 10000's
		if (iNumber >= 10000)
		{
			k = iNumber / 10000;
			HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
			x += iWidth;
		}
		else if (iFlags & (DHN_5DIGITS))
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw 1000's
		if (iNumber >= 1000)
		{
			k = (iNumber % 10000) / 1000;
			HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
			x += iWidth;
		}
		else if (iFlags & (DHN_5DIGITS | DHN_4DIGITS))
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw 100's
		if ( iNumber >= 100 )
		{
			k = (iNumber % 1000) / 100;
			HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
			x += iWidth;
		}
		else if ( iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS ) )
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw 10's
		if ( iNumber >= 10 )
		{
			k = ( iNumber % 100 ) / 10;
			HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
			x += iWidth;
		}
		else if ( iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS ) )
		{
			//SPR_DrawAdditive( 0, x, y, &rc );
			x += iWidth;
		}

		// SPR_Draw ones
		k = iNumber % 10;
		HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
		x += iWidth;
	}
	else	// 数值为 0 也照常画一个 0（否则开局 0:0 不显示）；
			// 并且必须和 1~9 的个位走同样的空位推进，否则 0 会比 1 偏左整整一格（13px）
	{
		if (iFlags & (DHN_5DIGITS))
			x += iWidth;

		if (iFlags & (DHN_5DIGITS | DHN_4DIGITS))
			x += iWidth;

		if (iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS))
			x += iWidth;

		if (iFlags & (DHN_5DIGITS | DHN_4DIGITS | DHN_3DIGITS | DHN_2DIGITS))
			x += iWidth;

		HUD_DrawTgaDigit( 0, x, y, iWidth, iHeight, r, g, b );
		x += iWidth;
	}

	return x;
}

int DrawUtils::DrawHudNumberScaled( int x, int y, int iFlags, int iNumber, int r, int g, int b, float flMul )
{
	float flOld = DrawUtils::s_flNumScaleMul;
	DrawUtils::s_flNumScaleMul = flMul;
	int iRet = DrawUtils::DrawHudNumber( x, y, iFlags, iNumber, r, g, b );
	DrawUtils::s_flNumScaleMul = flOld;
	return iRet;
}

int DrawUtils::DrawHudNumber2Scaled( int x, int y, int iNumber, int r, int g, int b, float flMul )
{
	float flOld = DrawUtils::s_flNumScaleMul;
	DrawUtils::s_flNumScaleMul = flMul;
	int iRet = DrawUtils::DrawHudNumber2( x, y, iNumber, r, g, b );
	DrawUtils::s_flNumScaleMul = flOld;
	return iRet;
}

int DrawUtils::DrawHudNumber2( int x, int y, bool DrawZero, int iDigits, int iNumber, int r, int g, int b )
{
	float flScale = ( gHUD.m_numScale && gHUD.m_numScale->value > 0.1f ) ? gHUD.m_numScale->value : 1.0f;
	flScale *= DrawUtils::s_flNumScaleMul;
	wrect_t rcRoot = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 );
	int iWidth = (int)( ( rcRoot.right - rcRoot.left ) * flScale );
	int iHeight = (int)( ( rcRoot.bottom - rcRoot.top ) * flScale );
	x += ( iDigits - 1 ) * iWidth;

	int ResX = x + iWidth;
	do
	{
		int k = iNumber % 10;
		iNumber /= 10;
		HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
		x -= iWidth;
		iDigits--;
	} while ( iNumber > 0 || ( iDigits > 0 && DrawZero ) );

	return ResX;
}

int DrawUtils::DrawHudNumber2( int x, int y, int iNumber, int r, int g, int b )
{
	float flScale = ( gHUD.m_numScale && gHUD.m_numScale->value > 0.1f ) ? gHUD.m_numScale->value : 1.0f;
	flScale *= DrawUtils::s_flNumScaleMul;
	wrect_t rcRoot = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 );
	int iWidth = (int)( ( rcRoot.right - rcRoot.left ) * flScale );
	int iHeight = (int)( ( rcRoot.bottom - rcRoot.top ) * flScale );

	int iDigits = 0;
	int temp    = iNumber;
	do
	{
		iDigits++;
		temp /= 10;
	} while ( temp > 0 );

	x += ( iDigits - 1 ) * iWidth;

	int ResX = x + iWidth;
	do
	{
		int k = iNumber % 10;
		iNumber /= 10;
		HUD_DrawTgaDigit( k, x, y, iWidth, iHeight, r, g, b );
		x -= iWidth;
	} while ( iNumber > 0 );

	return ResX;
}

void DrawUtils::Draw2DQuad( float x1, float y1, float x2, float y2 )
{
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );

	gEngfuncs.pTriAPI->TexCoord2f( 0, 0 );
	gEngfuncs.pTriAPI->Vertex3f( x1, y1, 0 );

	gEngfuncs.pTriAPI->TexCoord2f( 0, 1 );
	gEngfuncs.pTriAPI->Vertex3f( x1, y2, 0 );

	gEngfuncs.pTriAPI->TexCoord2f( 1, 1 );
	gEngfuncs.pTriAPI->Vertex3f( x2, y2, 0 );

	gEngfuncs.pTriAPI->TexCoord2f( 1, 0 );
	gEngfuncs.pTriAPI->Vertex3f( x2, y1, 0 );

	gEngfuncs.pTriAPI->End( );
}

int DrawUtils::HudStringLen( const char *szIt, float scale )
{
	int l;

	if (!szIt)
		return 1;

	// count length until we hit the null character or a newline character
	for ( l = 0; *szIt != 0 && *szIt != '\n'; szIt++ )
	{
		if( szIt[0] == '\\' && szIt[1] != '\n' &&
			(szIt[1] == 'y' || szIt[1] == 'w' || szIt[1] == 'd' || szIt[1] == 'R') ) // not sure is reversing handled correctly
		{
			szIt++;
			continue;
		}

		if( IsColorString( szIt ) ) // suck down, unreadable nicknames. Check even if hud_colored is off
		{
			szIt++;
			continue;
		}

		l += gHUD.m_scrinfo.charWidths[(unsigned char)*szIt] * scale;
	}
	return l;
}
