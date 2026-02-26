/*
 * mpu6050.h - MPU6050 IIO driver header
 */

#ifndef MPU6050_H
#define MPU6050_H

#include <linux/i2c.h>
#include <linux/iio/iio.h>
#include <linux/mutex.h>

/*-------------------------------------------------------------------------
 * MPU6050 Registers and Bits
 *-------------------------------------------------------------------------*/
#define MPU6050_WHO_AM_I_REG 0x75
#define MPU6050_WHO_AM_I_VALUE 0x68

#define MPU6050_ACCEL_XOUT_H 0x3B
#define MPU6050_ACCEL_YOUT_H 0x3D
#define MPU6050_ACCEL_ZOUT_H 0x3F

#define MPU6050_GYRO_XOUT_H 0x43
#define MPU6050_GYRO_YOUT_H 0x45
#define MPU6050_GYRO_ZOUT_H 0x47


#define MPU6050_TEMP_OUT_H 0x41
#define MPU6050_REG_PWR_MGMT_1  0x6B
#define CONFIG 0x1A
#define SMPLRT_DIV 0x19

#define MPU6050_REG_INT_PIN_CFG 0x37ㄋㄚ
#define MPU6050_REG_INT_ENABLE 0x38
#define MPU6050_REG_INT_STATUS 0x3A

struct mpu6050_data {
    struct i2c_client *client;
    struct mutex lock;
    struct iio_dev *indio_dev;
    struct iio_trigger *trig;
    s16 accel[3];
    s16 gyro[3];
};

#endif 