/*
gyro.h - built-in gyroscope aiming for CSMoE iOS client

Samples are fed from the iOS layer (CoreMotion, model/GyroBridge.m)
through IN_ClientGyroEvent(); IN_Move() consumes them every frame.
*/

#ifndef CL_GYRO_H
#define CL_GYRO_H

void IN_GyroInit( void );
void IN_GyroApply( float frametime, float *pitch, float *yaw );

#endif // CL_GYRO_H
