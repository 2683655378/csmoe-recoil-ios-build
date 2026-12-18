/*
gyro.cpp - built-in gyroscope aiming for CSMoE iOS client

Ported from Xash3D-FWGS in_gyro.c. CoreMotion samples arrive through
IN_ClientGyroEvent() from model/GyroBridge.m; IN_Move() calls
IN_GyroApply() once per frame, so gyro aiming stacks on top of touch look.

cvars:
  gyro_enable           1/0     master switch
  gyro_available        read   1 = CoreMotion gyro is running
  gyro_pitch            1.0    up/down sensitivity
  gyro_yaw              1.0    left/right sensitivity
  gyro_roll             0.0    tilt-to-turn sensitivity
  gyro_pitch_invert     1/0    invert pitch axis
  gyro_yaw_invert       1/0    invert yaw axis
  gyro_roll_invert      1/0    invert roll axis
  gyro_pitch_deadzone   deg/s
  gyro_yaw_deadzone     deg/s
  gyro_roll_deadzone    deg/s
  gyro_swap_xy          1/0    landscape axis mapping
*/

#include "hud.h"
#include "usercmd.h"
#include "cvardef.h"
#include "kbutton.h"
#include "keydefs.h"
#include "input.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define GYRO_EXPORT __attribute__(( visibility( "default" ) ))

static cvar_t *gyro_enable;
static cvar_t *gyro_available;
static cvar_t *gyro_pitch;
static cvar_t *gyro_yaw;
static cvar_t *gyro_roll;
static cvar_t *gyro_pitch_deadzone;
static cvar_t *gyro_yaw_deadzone;
static cvar_t *gyro_roll_deadzone;
static cvar_t *gyro_swap_xy;
static cvar_t *gyro_pitch_invert;
static cvar_t *gyro_yaw_invert;
static cvar_t *gyro_roll_invert;

static int gyro_hw_available = 0;
static float gyro_rate[3];

/*
================
IN_GyroInit
================
*/
void IN_GyroInit( void )
{
	gyro_enable = gEngfuncs.pfnRegisterVariable( "gyro_enable", "1", FCVAR_ARCHIVE );
	gyro_available = gEngfuncs.pfnRegisterVariable( "gyro_available", "0", 0 );
	gyro_pitch = gEngfuncs.pfnRegisterVariable( "gyro_pitch", "1.0", FCVAR_ARCHIVE );
	gyro_yaw = gEngfuncs.pfnRegisterVariable( "gyro_yaw", "1.0", FCVAR_ARCHIVE );
	gyro_roll = gEngfuncs.pfnRegisterVariable( "gyro_roll", "0.0", FCVAR_ARCHIVE );
	gyro_pitch_deadzone = gEngfuncs.pfnRegisterVariable( "gyro_pitch_deadzone", "0.5", FCVAR_ARCHIVE );
	gyro_yaw_deadzone = gEngfuncs.pfnRegisterVariable( "gyro_yaw_deadzone", "0.5", FCVAR_ARCHIVE );
	gyro_roll_deadzone = gEngfuncs.pfnRegisterVariable( "gyro_roll_deadzone", "0.5", FCVAR_ARCHIVE );
	gyro_swap_xy = gEngfuncs.pfnRegisterVariable( "gyro_swap_xy", "1", FCVAR_ARCHIVE );
	gyro_pitch_invert = gEngfuncs.pfnRegisterVariable( "gyro_pitch_invert", "0", FCVAR_ARCHIVE );
	gyro_yaw_invert = gEngfuncs.pfnRegisterVariable( "gyro_yaw_invert", "0", FCVAR_ARCHIVE );
	gyro_roll_invert = gEngfuncs.pfnRegisterVariable( "gyro_roll_invert", "0", FCVAR_ARCHIVE );

	gyro_rate[0] = gyro_rate[1] = gyro_rate[2] = 0.0f;

	/* CoreMotion may have started before the client dll was loaded */
	if( gyro_available )
		gyro_available->value = gyro_hw_available ? 1.0f : 0.0f;
}

/*
================
IN_ClientGyroSetAvailable

Called from the iOS layer when CoreMotion has (or lost) a gyro.
================
*/
extern "C" GYRO_EXPORT void IN_ClientGyroSetAvailable( int available )
{
	gyro_hw_available = available ? 1 : 0;
	if( gyro_available )
		gyro_available->value = gyro_hw_available ? 1.0f : 0.0f;
}

/*
================
IN_ClientGyroEvent

Raw gyroscope sample in radians per second, device axes.
================
*/
extern "C" GYRO_EXPORT void IN_ClientGyroEvent( float *data )
{
	if( !data )
		return;
	gyro_rate[0] = data[0];
	gyro_rate[1] = data[1];
	gyro_rate[2] = data[2];
}

/*
================
IN_GyroApply

Adds this frame's gyroscope rotation to the look deltas.
================
*/
void IN_GyroApply( float frametime, float *pitch, float *yaw )
{
	float mapped[3], ft;

	if( !pitch || !yaw )
		return;
	if( !gyro_enable || !gyro_enable->value )
		return;
	if( !gyro_hw_available )
		return;

	if( gyro_swap_xy->value )
	{
		/* landscape: device y -> pitch, device x -> yaw */
		mapped[0] = -gyro_rate[1] * ( 180.0f / M_PI );
		mapped[1] =  gyro_rate[0] * ( 180.0f / M_PI );
	}
	else
	{
		mapped[0] = gyro_rate[0] * ( 180.0f / M_PI );
		mapped[1] = gyro_rate[1] * ( 180.0f / M_PI );
	}
	mapped[2] = gyro_rate[2] * ( 180.0f / M_PI );

	if( fabs( mapped[0] ) < gyro_pitch_deadzone->value ) mapped[0] = 0;
	if( fabs( mapped[1] ) < gyro_yaw_deadzone->value ) mapped[1] = 0;
	if( fabs( mapped[2] ) < gyro_roll_deadzone->value ) mapped[2] = 0;

	ft = frametime;
	if( ft <= 0 || ft > 0.5f )
		ft = 1.0f / 120.0f;

	/* 开镜（武器 zoom）时画面被放大，同样的角度变化在屏幕上会显得更快。
	   触摸视角走引擎的 zoom_sens_ratio 缩放，陀螺仪绕过了它，
	   所以这里按当前 FOV / 默认 FOV 的比例补偿一下，
	   保证腰射和开镜时"手上转同样的角度、准心走同样的距离"。 */
	{
		extern float HUD_GetFOV( void );
		float fovNow = HUD_GetFOV();
		cvar_t *defFov = gEngfuncs.pfnGetCvarPointer( "default_fov" );
		float fovDef = ( defFov && defFov->value > 1.0f ) ? defFov->value : 90.0f;

		if( fovNow < 1.0f || fovNow > 179.0f )
			fovNow = fovDef;

		if( fovDef > 1.0f )
		{
			float zoomRatio = tan( fovNow * M_PI / 360.0f ) / tan( fovDef * M_PI / 360.0f );

			// 纯线性补偿在低倍镜（一级镜 40°）会显得偏慢，
			// 用 0.7 次幂做温和衰减：一级镜约 0.49，二级镜仍明显变慢
			float zoomScale = pow( zoomRatio, 0.7f );

			// 极端 zoom 时不要压到完全没有手感
			if( zoomScale < 0.20f ) zoomScale = 0.20f;
			if( zoomScale > 1.0f ) zoomScale = 1.0f;

			*pitch -= gyro_pitch->value * ( gyro_pitch_invert->value ? -1.0f : 1.0f ) * mapped[0] * ft * zoomScale;
			*yaw   += gyro_yaw->value * ( gyro_yaw_invert->value ? -1.0f : 1.0f ) * mapped[1] * ft * zoomScale;
			*yaw   += gyro_roll->value * ( gyro_roll_invert->value ? -1.0f : 1.0f ) * mapped[2] * ft * zoomScale;

			gyro_rate[0] = gyro_rate[1] = gyro_rate[2] = 0.0f;
			return;
		}
	}

	*pitch -= gyro_pitch->value * ( gyro_pitch_invert->value ? -1.0f : 1.0f ) * mapped[0] * ft;
	*yaw   += gyro_yaw->value * ( gyro_yaw_invert->value ? -1.0f : 1.0f ) * mapped[1] * ft;
	*yaw   += gyro_roll->value * ( gyro_roll_invert->value ? -1.0f : 1.0f ) * mapped[2] * ft;

	gyro_rate[0] = gyro_rate[1] = gyro_rate[2] = 0.0f;
}
