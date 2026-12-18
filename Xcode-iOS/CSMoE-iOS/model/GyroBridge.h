/*
GyroBridge.h - CoreMotion gyro bridge (feeds samples into the client dll)
*/
#ifndef GYROBRIDGE_H
#define GYROBRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

void GyroBridge_Start( void );
void GyroBridge_Stop( void );

#ifdef __cplusplus
}
#endif

#endif
