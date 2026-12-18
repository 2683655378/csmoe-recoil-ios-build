/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "Framework.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "CheckBox.h"
#include "Slider.h"
#include "Field.h"
#include "SpinControl.h"
#include "YesNoMessageBox.h"
#include "PlayerModelView.h"
#include "StringArrayModel.h"

#define ART_BANNER		"gfx/shell/head_customize"

#define MAX_PLAYERMODELS	100

static struct
{
	const char *name;
	unsigned char r;
	unsigned char g;
	unsigned char b;
} g_LogoColors[] =
{
{ "orange", 255, 120, 24  },
{ "yellow",	225, 180, 24  },
{ "blue",   0,   60,  255 },
{ "ltblue", 0,   167, 255 },
{ "green",  0,   167, 0   },
{ "red",    255, 43,  0   },
{ "brown",  123, 73,  0   },
{ "ltgray", 100, 100, 100 },
{ "dkgray", 36,  36,  36  },
};


static class CMenuPlayerSetup : public CMenuFramework
{
private:
	void _Init() override;
public:
	CMenuPlayerSetup() : CMenuFramework( "CMenuPlayerSetup" ), msgBox( true ) { }

	void SetConfig();
	void UpdateLogo();
	void ApplyColorToImagePreview();
	void ApplyColorToLogoPreview();
	void WriteNewLogo();
	void SaveAndPopMenu() override;

	class CLogosListModel : public CStringArrayModel
	{
	public:
		CLogosListModel() : CStringArrayModel( (const char *)logos, CS_SIZE, 0 ) {}
		void Update();

	private:
		char logos[MAX_PLAYERMODELS][CS_SIZE];
	} logosModel;

	CMenuField	name;

	class CMenuLogoPreview : public CMenuBaseItem
	{
	public:
		virtual void Draw();
		int r, g, b;
		HIMAGE hImage;
	} logoImage;


	CMenuSpinControl	logo;
	CMenuSpinControl	logoColor;
	CMenuCheckBox	extendedMenus;

	// voice chat settings (voice_* cvars are provided by engine)
	class CMenuVoiceNote : public CMenuBaseItem
	{
	public:
		virtual void Draw();
	} voiceNote;

	CMenuCheckBox	enableVoice;
	CMenuSlider		voiceTransmit;
	CMenuSlider		voiceReceive;


	CMenuYesNoMessageBox msgBox;

	bool bHasLogos;

} uiPlayerSetup;

void CMenuPlayerSetup::CMenuLogoPreview::Draw()
{
	UI_DrawString( font, m_scPos.x, m_scPos.y - m_scChSize * 1.6f, m_scSize.w, m_scChSize,
		"Spray Logo", colorBase, m_scChSize, QM_LEFT, ETF_SHADOW );

	if( !hImage )
	{
		// draw the background
		UI_FillRect( m_scPos, m_scSize, uiPromptBgColor );

		UI_DrawString( font, m_scPos, m_scSize, "No logo", colorBase, m_scChSize, QM_CENTER, ETF_SHADOW );
	}
	else
	{
		EngFuncs::PIC_Set( hImage, r, g, b, 255 );
		EngFuncs::PIC_Draw( m_scPos, m_scSize );
	}

	// draw the rectangle
	if( eFocusAnimation == QM_HIGHLIGHTIFFOCUS && IsCurrentSelected() )
		UI_DrawRectangle( m_scPos, m_scSize, uiInputTextColor );
	else
		UI_DrawRectangle( m_scPos, m_scSize, uiInputFgColor );

}

/*
=================
CMenuPlayerSetup::CMenuVoiceNote::Draw
=================
*/
void CMenuPlayerSetup::CMenuVoiceNote::Draw()
{
	UI_DrawString( font, m_scPos, m_scSize, "* Uses Opus Codec.", colorBase, m_scChSize, QM_LEFT, ETF_SHADOW );
	UI_DrawString( font, m_scPos.x, m_scPos.y + m_scChSize * 1.4f, m_scSize.w, m_scSize.h,
		"Open, royalty-free, highly versatile audio codec.", colorBase, m_scChSize, QM_LEFT, ETF_SHADOW );
}

/*
=================
CMenuPlayerSetup::FindLogos

=================
*/
void CMenuPlayerSetup::CLogosListModel::Update( void )
{
	char	**filenames;
	int numFiles, i;

	m_iCount = 0;

	// Get file list
	filenames = EngFuncs::GetFilesList( "logos/*.bmp", &numFiles, FALSE );

	if( !filenames || !numFiles )
	{
		m_iCount = 0;
		return;
	}

	// build the model list
	for( i = 0; i < numFiles; i++ )
	{
		char logoFileName[CS_SIZE];

		Q_strncpy( logoFileName, filenames[i], sizeof( logos[0] ) );
		COM_FileBase( logoFileName, logos[m_iCount] );

		// ignore remapped.bmp
		if( !stricmp( logos[m_iCount], "remapped" ) )
			continue;

		m_iCount++;
	}
}

/*
=================
UI_PlayerSetup_SetConfig
=================
*/
void CMenuPlayerSetup::SetConfig( void )
{
	name.WriteCvar();
	extendedMenus.WriteCvar();
	enableVoice.WriteCvar();
	voiceTransmit.WriteCvar();
	voiceReceive.WriteCvar();
	WriteNewLogo();
}

void CMenuPlayerSetup::SaveAndPopMenu()
{
	if( !UI::Names::CheckIsNameValid( name.GetBuffer() ) )
	{
		msgBox.Show();
		return;
	}

	SetConfig();
	CMenuFramework::SaveAndPopMenu();
}

void CMenuPlayerSetup::UpdateLogo()
{
	char image[256];
	const char *mdl = logo.GetCurrentString();

	if( !mdl || !mdl[0] )
	{
		return;
	}

	snprintf( image, 256, "logos/%s.bmp", mdl );
	logoImage.hImage = EngFuncs::PIC_Load( image, 0 );
	ApplyColorToLogoPreview();

	EngFuncs::CvarSetString( "cl_logofile", mdl );
}

void CMenuPlayerSetup::ApplyColorToLogoPreview()
{
	const char *logoColorStr = logoColor.GetCurrentString();

	for( size_t i = 0; i < ARRAYSIZE( g_LogoColors ); i++ )
	{
		if( !stricmp( logoColorStr, g_LogoColors[i].name ))
		{
			logoImage.r = g_LogoColors[i].r;
			logoImage.g = g_LogoColors[i].g;
			logoImage.b = g_LogoColors[i].b;
			return;
		}
	}

	logoImage.r = 255;
	logoImage.g = 255;
	logoImage.b = 255;
}

void CMenuPlayerSetup::WriteNewLogo( void )
{
#ifdef NEW_ENGINE_INTERFACE
	if( !bHasLogos )
		return;

	char filename[1024];
	CBMP *bmpFile;

	snprintf( filename, sizeof( filename ), "logos/%s.bmp", logo.GetCurrentString() );
	bmpFile = CBMP::LoadFile( filename );

	// not valid logo BMP file
	if( !bmpFile )
		return;

	// remap logo if needed
	bmpFile->RemapLogo( logoImage.r, logoImage.g, logoImage.b );

	EngFuncs::DeleteFile( "custom.hpk" );
	EngFuncs::DeleteFile( "logos/remapped.bmp" );
	EngFuncs::COM_SaveFile( "logos/remapped.bmp", bmpFile->GetBitmap(), bmpFile->GetBitmapHdr()->fileSize );

	delete bmpFile;
#endif
}

/*
=================
UI_PlayerSetup_Init
=================
*/
void CMenuPlayerSetup::_Init( void )
{
	bool hideModels = false;
	bool hideLogos = false;
	bool hasLogos = false;
	int addFlags = 0;

	// disable playermodel preview for HLRally to prevent crash
	bHasLogos = false;

	if( !stricmp( gMenu.m_gameinfo.gamefolder, "hlrally" ))
		hideModels = true;

	if( gMenu.m_gameinfo.flags & GFL_NOMODELS )
		addFlags |= QMF_INACTIVE;

	banner.SetPicture(ART_BANNER);

	name.SetNameAndStatus( "Player name","Enter your multiplayer display name" );
	name.iMaxLength = 32;
	name.LinkCvar( "name" );
	name.SetRect( 360, 270, 300, 36 );


	extendedMenus.SetCoord( 460, 660 );
	extendedMenus.SetNameAndStatus( "Extended Touch Menu", "Force radio commands through the touch menu" );
	extendedMenus.LinkCvar( "_extended_menus" );

	// voice chat block, mirrors cs16-client Customize page
	enableVoice.SetCoord( 77, 480 );
	enableVoice.SetNameAndStatus( "Enable voice in this game", "Enable voice chat" );
	enableVoice.LinkCvar( "voice_enable" );
	enableVoice.onChanged = CMenuEditable::WriteCvarCb;

	voiceTransmit.SetNameAndStatus( "Voice transmit volume", "Set voice transmit volume level" );
	voiceTransmit.Setup( 0.0f, 1.0f, 0.05f );
	voiceTransmit.LinkCvar( "voice_transmit_scale" );
	voiceTransmit.onChanged = CMenuEditable::WriteCvarCb;
	voiceTransmit.SetRect( 77, 545, 240, 24 );

	voiceReceive.SetNameAndStatus( "Voice receive volume", "Set incoming voice volume level" );
	voiceReceive.Setup( 0.0f, 1.0f, 0.05f );
	voiceReceive.LinkCvar( "voice_scale" );
	voiceReceive.onChanged = CMenuEditable::WriteCvarCb;
	voiceReceive.SetRect( 77, 610, 240, 24 );

	voiceNote.SetCharSize( QM_SMALLFONT );
	voiceNote.SetRect( 77, 655, 320, 80 );

	msgBox.SetMessage( "Please, choose another player name" );
	msgBox.Link( this );

	AddItem( background );
	AddItem( banner );

	AddButton( "Done", "Go back to the Multiplayer Menu", PC_DONE, VoidCb( &CMenuPlayerSetup::SaveAndPopMenu ) );
	CMenuPicButton *gameOpt = AddButton( "Game options", "Configure handness, fov and other advanced options", PC_GAME_OPTIONS );
	SET_EVENT_MULTI( gameOpt->onActivated,
	{
		((CMenuPlayerSetup*)pSelf->Parent())->SetConfig();
		UI_AdvUserOptions_Menu();
	});

	AddButton( "Advanced Options", "", PC_ADV_OPT, UI_GameOptions_Menu );
	AddButton( "Crosshair", "Crosshair size, color and shape", PC_CUSTOMIZE, UI_Crosshair_Menu );
	gameOpt->SetGrayed( !UI_AdvUserOptions_IsAvailable() );


	if( !hideLogos )
	{
		logosModel.Update();
		hasLogos = ( logosModel.GetRows() != 0 );
		bHasLogos = hasLogos;

		if( !hasLogos )
		{
			// no spraypaint files on disk: fall back to the built-in logo from WAD/pak
			EngFuncs::CvarSetString( "cl_logofile", "lambda" );
		}

		// spraypaint preview and color button, positioned like cs16-client customize page
		logoImage.SetRect( 460, 370, 200, 200 );

		if( hasLogos )
		{
			logo.Setup( &logosModel );
			logo.SetNameAndStatus( "", "Select spray logo" );
			logo.LinkCvar( "cl_logofile", CMenuEditable::CVAR_STRING );
			logo.onChanged = VoidCb( &CMenuPlayerSetup::UpdateLogo );
			logo.SetRect( 460, logoImage.pos.y + logoImage.size.h + UI_OUTLINE_WIDTH, 240, 32 );
		}

		static const char *itemlist[ARRAYSIZE( g_LogoColors )];
		static CStringArrayModel colors( itemlist, ARRAYSIZE( g_LogoColors ) );
		for( size_t i = 0; i < ARRAYSIZE( g_LogoColors ); i++ )
			itemlist[i] = g_LogoColors[i].name;

		logoColor.Setup( &colors );
		logoColor.SetNameAndStatus( "Choose logo color", "Select spraypaint color" );
		logoColor.LinkCvar( "cl_logocolor", CMenuEditable::CVAR_STRING );
		logoColor.onChanged = VoidCb( &CMenuPlayerSetup::ApplyColorToLogoPreview );
		logoColor.SetRect( 460, ( hasLogos ? logo.pos.y + logo.size.h : logoImage.pos.y + logoImage.size.h ) + UI_OUTLINE_WIDTH, 240, 32 );
	}

	AddItem( name );
	AddItem( extendedMenus );

	AddItem( enableVoice );
	AddItem( voiceTransmit );
	AddItem( voiceReceive );
	AddItem( voiceNote );


	if( !hideLogos )
	{
		if( hasLogos )
		{
			AddItem( logo );
			UpdateLogo();
		}
		AddItem( logoColor );
		AddItem( logoImage );

		// default tint; real value arrives via Reload()/onChanged once the spinner is ready
		logoImage.r = logoImage.g = logoImage.b = 255;
	}
}

/*
=================
UI_PlayerSetup_Precache
=================
*/
void UI_PlayerSetup_Precache( void )
{
	EngFuncs::PIC_Load( ART_BANNER );
}

/*
=================
UI_PlayerSetup_Menu
=================
*/
void UI_PlayerSetup_Menu( void )
{
	if ( gMenu.m_gameinfo.gamemode == GAME_SINGLEPLAYER_ONLY )
		return;


	uiPlayerSetup.Show();


}
ADD_MENU( menu_playersetup, UI_PlayerSetup_Precache, UI_PlayerSetup_Menu );
