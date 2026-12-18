/*
cjkfont.h - 运行时 TrueType 中文字体渲染（HUD / 控制台字符串用）

用途：引擎自带的 bitmap 字体只有 256 个字形，中文 UTF-8 经过
Con_UtfProcessChar 全部变成 '?'。这里用 stb_truetype 把 pak 里的
resource/font/df_gb_y9.ttf 按需栅格化进一张图集，供 pfnDrawConsoleString
等 HUD 文本接口在遇到非 ASCII 字符时改走这条路径。
*/
#ifndef CJKFONT_H
#define CJKFONT_H
#ifdef __cplusplus
extern "C" {
#endif

#include "common.h"

qboolean CJK_Available( void );
qboolean CJK_NeedsTTF( const char *str );

// 以 (x,y) 为字符格左上角画一整行 UTF-8；返回本行像素宽度
int CJK_DrawString( int x, int y, const char *str, const byte *color, int cellH );
// 只算宽度，不画
int CJK_StringLen( const char *str, int cellH );

#ifdef __cplusplus
}
#endif
#endif // CJKFONT_H
