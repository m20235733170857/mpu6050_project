/* SPDX-License-Identifier: GPL-2.0 */
/*
 * mpu6050.h - shared definitions for the MPU6050 IIO driver
 */
#ifndef MPU6050_H
#define MPU6050_H

#include <linux/i2c.h>
#include <linux/iio/iio.h>
#include <linux/mutex.h>
#include <linux/types.h>

/* ----------------------- Register map ----------------------- */
#define MPU6050_REG_SMPLRT_DIV		0x19
#define MPU6050_REG_CONFIG		    0x1A
#define MPU6050_REG_GYRO_CONFIG		0x1B
#define MPU6050_REG_ACCEL_CONFIG	0x1C
#define MPU6050_REG_INT_PIN_CFG		0x37
#define MPU6050_REG_INT_ENABLE		0x38
#define MPU6050_REG_INT_STATUS		0x3A
#define MPU6050_REG_ACCEL_XOUT_H	0x3B
#define MPU6050_REG_ACCEL_YOUT_H	0x3D
#define MPU6050_REG_ACCEL_ZOUT_H	0x3F
#define MPU6050_REG_TEMP_OUT_H		0x41
#define MPU6050_REG_GYRO_XOUT_H		0x43
#define MPU6050_REG_GYRO_YOUT_H		0x45
#define MPU6050_REG_GYRO_ZOUT_H		0x47
#define MPU6050_REG_PWR_MGMT_1		0x6B
#define MPU6050_REG_WHO_AM_I		0x75

#define MPU6050_WHO_AM_I_VAL		0x68
#define MPU6050_BURST_LEN		    14	    /* accel 6 + temp 2 + gyro 6 */

/* ------------------------ Sample rate ------------------------ */
#define MPU6050_DEFAULT_SAMPLE_HZ	10
#define MPU6050_MIN_SAMPLE_HZ		4	    /* 1kHz / 256 */
#define MPU6050_MAX_SAMPLE_HZ		1000

/* --------------------------- Scales -------------------------- */
/* 9.80665 / 16384 m/s^2 per LSB, in nano units */
#define MPU6050_ACCEL_SCALE_NANO	598551
/* (pi / 180) / 131 rad/s per LSB, in nano units */
#define MPU6050_GYRO_SCALE_NANO		133231
/* temp: (raw + 12420) * 2.941176 = milli-degC */
#define MPU6050_TEMP_OFFSET		    12420
#define MPU6050_TEMP_SCALE_MICRO	941176

/* One burst read, already converted to CPU endian */
struct mpu6050_sample {
	s16 accel[3];
	s16 temp;
	s16 gyro[3];
};

struct mpu6050_data {
	struct i2c_client *client;
	struct mutex lock;		/* serialises burst reads */
	struct iio_trigger *trig;
	unsigned int sample_hz;
};

/* ---- Layer 2: register access (mpu6050.c) ---- */
int mpu6050_check_id(struct mpu6050_data *data);
int mpu6050_hw_init(struct mpu6050_data *data);
int mpu6050_power_off(struct mpu6050_data *data);
int mpu6050_set_sample_rate(struct mpu6050_data *data, unsigned int hz);
int mpu6050_config_int_pin(struct mpu6050_data *data);
int mpu6050_irq_enable(struct mpu6050_data *data, bool enable);
int mpu6050_read_axis(struct mpu6050_data *data, u8 reg, int *val);
int mpu6050_read_sample(struct mpu6050_data *data, struct mpu6050_sample *s);

/* ---- Layer 3: integration (mpu6050_buffer.c) ---- */
int mpu6050_buffer_setup(struct iio_dev *indio_dev);

#endif /* MPU6050_H */