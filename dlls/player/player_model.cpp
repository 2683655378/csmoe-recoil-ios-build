#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"

namespace sv {

// 只保留 SAS 一个人物：12 个槽位全部指向 sas.mdl（保卫/潜伏都不再区分）
// 保卫 / 潜伏 各留一套人物，不再一个模型打两边：
//   保卫（CT）= models/player/GR_SAS/GR_SAS.mdl
//   潜伏（T） = models/player/BL_SAS/BL_SAS.mdl
// 槽位 0 保持 models/player.mdl（引擎/观战分支会直接 SET_MODEL 这个名字，缺了会闪退）
// 缺资源时退回 urban / terror，保证不会白模
#define CHAR_VARIANTS 2		// 0 = SAS（男），1 = ULP（女）

// 体型表：0 = SAS，1 = ULP；每套 12 槽，保卫 / 潜伏各一个模型
static const char *sModelChars[CHAR_VARIANTS][12] =
{
	{	// SAS
		"models/player.mdl",
		"models/player/BL_SAS/BL_SAS.mdl",
		"models/player/GR_SAS/GR_SAS.mdl",
		"models/player/GR_SAS/GR_SAS.mdl",
		"models/player/GR_SAS/GR_SAS.mdl",
		"models/player/BL_SAS/BL_SAS.mdl",
		"models/player/BL_SAS/BL_SAS.mdl",
		"models/player/GR_SAS/GR_SAS.mdl",
		"models/player/BL_SAS/BL_SAS.mdl",
		"models/player/GR_SAS/GR_SAS.mdl",
		"models/player/BL_SAS/BL_SAS.mdl",
		"models/player/BL_SAS/BL_SAS.mdl"
	},
	{	// ULP（女角色）
		"models/player.mdl",
		"models/player/BL_ULP/BL_ULP.mdl",
		"models/player/GR_ULP/GR_ULP.mdl",
		"models/player/GR_ULP/GR_ULP.mdl",
		"models/player/GR_ULP/GR_ULP.mdl",
		"models/player/BL_ULP/BL_ULP.mdl",
		"models/player/BL_ULP/BL_ULP.mdl",
		"models/player/GR_ULP/GR_ULP.mdl",
		"models/player/BL_ULP/BL_ULP.mdl",
		"models/player/GR_ULP/GR_ULP.mdl",
		"models/player/BL_ULP/BL_ULP.mdl",
		"models/player/BL_ULP/BL_ULP.mdl"
	}
};

// 当前使用哪一套：读仓库角色（cl_character = ulp_gr / ulp_bl 时用 ULP）
// 本地玩家在角色仓库里选的是不是 ULP（女角色）
bool PlayerModel_IsULPSelected( void )
{
	const char *sel = CVAR_GET_STRING( "cl_character" );

	if( !sel || !sel[0] )
		return false;

	return ( !Q_stricmp( sel, "ulp_gr" ) || !Q_stricmp( sel, "ulp_bl" ) || !Q_stricmp( sel, "ulp" ) );
}

#define MODEL_SLOTS 12

static const char *sFallbackCT = "models/player/urban/urban.mdl";
static const char *sFallbackT  = "models/player/terror/terror.mdl";

// 实际生效的表：两套各自逐槽查资源，缺的替换成阵营默认
static const char *sPlayerModelFiles[CHAR_VARIANTS][MODEL_SLOTS] = { { 0 } };

static bool ModelFileExists( const char *path )
{
	int len = 0;
	byte *p = (byte *)LOAD_FILE_FOR_ME( (char *)path, &len );
	bool ok = ( p != NULL && len > 0 );

	if( p ) FREE_FILE( p );

	return ok;
}

static bool ModelSlotIsT( int i )
{
	// 1/5/6/8/10/11 是潜伏方，其余保卫方
	return ( i == 1 || i == 5 || i == 6 || i == 8 || i == 10 || i == 11 );
}

static void PlayerModel_Resolve()
{
	for( int v = 0; v < CHAR_VARIANTS; v++ )
	{
		for( int i = 0; i < MODEL_SLOTS; i++ )
		{
			const char *want = sModelChars[v][i];
			const char *fallback = ModelSlotIsT( i ) ? sFallbackT : sFallbackCT;

			if( ModelFileExists( want ) )
				sPlayerModelFiles[v][i] = want;
			else
			{
				sPlayerModelFiles[v][i] = fallback;

				if( i != 8 && i != 9 && v == 0 )
					ALERT( at_console, "Player model missing: %s -> falling back to %s\n", want, fallback );
			}
		}
	}
}

const char *PlayerModel_TeamUserName(int iTeam, bool bFemale)
{
	// 1 = TERRORIST（潜伏）、2 = CT（保卫）
	const int iChar = bFemale ? 1 : 0;
	const char *want = sModelChars[iChar][( iTeam == 1 ) ? 1 : 2];

	if( ModelFileExists( want ) )
	{
		if( iTeam == 1 )
			return bFemale ? "BL_ULP" : "BL_SAS";

		return bFemale ? "GR_ULP" : "GR_SAS";
	}

	// 女角色缺资源时先退回 SAS，再退回 1.6 的 urban / terror
	if( iChar == 1 )
	{
		const char *sas = ( iTeam == 1 ) ? "models/player/BL_SAS/BL_SAS.mdl" : "models/player/GR_SAS/GR_SAS.mdl";

		if( ModelFileExists( sas ) )
			return ( iTeam == 1 ) ? "BL_SAS" : "GR_SAS";
	}

	return ( iTeam == 1 ) ? "terror" : "urban";
}

const char *Client_ApperanceToModel(int iApperance, bool bFemale)
{
	if( iApperance < 0 || iApperance >= MODEL_SLOTS )
		iApperance = 9;

	const int v = bFemale ? 1 : 0;

	if( !sPlayerModelFiles[v][iApperance] )
		PlayerModel_Resolve();

	return sPlayerModelFiles[v][iApperance];
}

void PlayerModel_Precache()
{
	PlayerModel_Resolve();

	for( int v = 0; v < CHAR_VARIANTS; v++ )
	{
		for( int i = 0; i < MODEL_SLOTS; i++ )
			PRECACHE_MODEL( (char *)sPlayerModelFiles[v][i] );
	}
}

void PlayerModel_ForceUnmodified(const Vector &vMin, const Vector &vMax)
{
	PlayerModel_Resolve();

	for( int v = 0; v < CHAR_VARIANTS; v++ )
	{
		for( int i = 0; i < MODEL_SLOTS; i++ )
			ENGINE_FORCE_UNMODIFIED( force_model_specifybounds, (float *)&vMin, (float *)&vMax, sPlayerModelFiles[v][i] );
	}
}

}
