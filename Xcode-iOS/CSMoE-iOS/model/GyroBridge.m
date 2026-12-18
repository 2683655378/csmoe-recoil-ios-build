/*
GyroBridge.m - feeds CoreMotion gyroscope samples into the client dll
*/

#import <Foundation/Foundation.h>
#import <CoreMotion/CoreMotion.h>

extern void IN_ClientGyroEvent( float *data );
extern void IN_ClientGyroSetAvailable( int available );

static CMMotionManager *g_motionManager = nil;
static NSOperationQueue *g_gyroQueue = nil;

void GyroBridge_Start( void )
{
	if( g_motionManager ) return;

	g_motionManager = [[CMMotionManager alloc] init];
	if( !g_motionManager.gyroAvailable )
	{
		NSLog( @"[gyro] CoreMotion gyro unavailable" );
		g_motionManager = nil;
		return;
	}

	g_gyroQueue = [[NSOperationQueue alloc] init];
	g_gyroQueue.maxConcurrentOperationCount = 1;
	g_motionManager.gyroUpdateInterval = 1.0 / 120.0;

	[g_motionManager startGyroUpdatesToQueue:g_gyroQueue withHandler:^( CMGyroData *gyroData, NSError *error ) {
		if( !gyroData || error ) return;
		float v[3] = {
			(float)gyroData.rotationRate.x,
			(float)gyroData.rotationRate.y,
			(float)gyroData.rotationRate.z
		};
		IN_ClientGyroEvent( v );
	}];

	IN_ClientGyroSetAvailable( 1 );
	NSLog( @"[gyro] CoreMotion gyro started" );
}

void GyroBridge_Stop( void )
{
	if( !g_motionManager ) return;
	[g_motionManager stopGyroUpdates];
	g_motionManager = nil;
	g_gyroQueue = nil;
	IN_ClientGyroSetAvailable( 0 );
}
