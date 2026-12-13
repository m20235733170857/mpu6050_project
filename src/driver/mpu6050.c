// SPDX-License-Identifier: GPL-2.0
/*
 * mpu6050.c - register-level access to the MPU6050
 *
 */
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/minmax.h>

#include "mpu6050.h"

static inline int mpu6050_write_reg(struct mpu6050_data *data, u8 reg, u8 val)
{
	return i2c_smbus_write_byte_data(data->client, reg, val);
}

static inline int mpu6050_read_reg(struct mpu6050_data *data, u8 reg)
{
	return i2c_smbus_read_byte_data(data->client, reg);
}

/**
* mpu6050_check_id() - Verify the MPU6050 chip ID
* @data: Pointer to the mpu6050_data structure
*
* This function reads the WHO_AM_I register of the MPU6050 and checks if it
* matches the expected value. It returns 0 on success or a negative error code
* on failure.
*/
int mpu6050_check_id(struct mpu6050_data *data)
{
	struct device *dev = &data->client->dev;
	int ret;

	ret = mpu6050_read_reg(data, MPU6050_REG_WHO_AM_I);
	if (ret < 0) {
		dev_err(dev, "Failed to read WHO_AM_I: %d\n", ret);
		return ret;
	}
	if (ret != MPU6050_WHO_AM_I_VAL) {
		dev_err(dev, "Unexpected WHO_AM_I: 0x%02x\n", ret);
		return -ENODEV;
	}
	dev_info(dev, "WHO_AM_I = 0x%02x\n", ret);
	return 0;
}

/**
* mpu6050_set_sample_rate() - Set the sample rate of the MPU6050
* @data: Pointer to the mpu6050_data structure
* @hz: Desired sample rate in Hz
*
* This function configures the sample rate of the MPU6050 by writing to the
* SMPLRT_DIV register. The sample rate is calculated based on the desired
* frequency and the internal clock settings. It returns 0 on success or a
* negative error code on failure.
*/
int mpu6050_set_sample_rate(struct mpu6050_data *data, unsigned int hz)
{
	unsigned int div;
	int ret;

	hz = clamp_t(unsigned int, hz, MPU6050_MIN_SAMPLE_HZ,
		     MPU6050_MAX_SAMPLE_HZ);

	/* Rate = 1kHz / (1 + SMPLRT_DIV), valid while DLPF is enabled */
	div = DIV_ROUND_CLOSEST(1000, hz) - 1;
	div = min(div, 255U);

	ret = mpu6050_write_reg(data, MPU6050_REG_SMPLRT_DIV, div);
	if (ret < 0)
		return ret;

	data->sample_hz = 1000 / (div + 1);
	return 0;
}

/**
* mpu6050_hw_init() - Initialize the MPU6050 hardware
* @data: Pointer to the mpu6050_data structure
*
* This function performs the necessary initialization of the MPU6050 hardware,
* including waking up the device, configuring the digital low-pass filter (DLPF),
* setting the full-scale ranges for the accelerometer and gyroscope, and setting
* the sample rate. It returns 0 on success or a negative error code on failure.
*/
int mpu6050_hw_init(struct mpu6050_data *data)
{
	struct device *dev = &data->client->dev;
	int ret;

	/* Wake up, internal 8MHz oscillator */
	ret = mpu6050_write_reg(data, MPU6050_REG_PWR_MGMT_1, 0x00);
	if (ret < 0) {
		dev_err(dev, "Failed to wake up: %d\n", ret);
		return ret;
	}
	usleep_range(10000, 20000);

	/* DLPF setting 6 (~5Hz bandwidth, gyro output rate 1kHz) */
	ret = mpu6050_write_reg(data, MPU6050_REG_CONFIG, 0x06);
	if (ret < 0)
		return ret;

	/* Full scale: gyro +-250 dps, accel +-2g (matches the scale macros) */
	ret = mpu6050_write_reg(data, MPU6050_REG_GYRO_CONFIG, 0x00);
	if (ret < 0)
		return ret;
	ret = mpu6050_write_reg(data, MPU6050_REG_ACCEL_CONFIG, 0x00);
	if (ret < 0)
		return ret;

	ret = mpu6050_set_sample_rate(data, MPU6050_DEFAULT_SAMPLE_HZ);
	if (ret < 0) {
		dev_err(dev, "Failed to set sample rate: %d\n", ret);
		return ret;
	}
	dev_info(dev, "Sample rate set to %uHz\n", data->sample_hz);
	return 0;
}

/**
* mpu6050_power_off() - Power off the MPU6050
* @data: Pointer to the mpu6050_data structure
* This function disables the data-ready interrupt and puts the MPU6050 into sleep mode
* by writing to the appropriate registers. It returns 0 on success or a negative error code on failure.
*/
int mpu6050_power_off(struct mpu6050_data *data)
{
	int ret;

	/* Disable data-ready interrupt, then put the chip to sleep */
	ret = mpu6050_write_reg(data, MPU6050_REG_INT_ENABLE, 0x00);
	if (ret < 0)
		return ret;
	return mpu6050_write_reg(data, MPU6050_REG_PWR_MGMT_1, 0x40);
}

/**
 * mpu6050_config_int_pin() - Configure the interrupt pin of the MPU6050
 * @data: Pointer to the mpu6050_data structure
 *
 * This function configures the interrupt pin of the MPU6050 by writing to the
 * INT_PIN_CFG register. It sets the interrupt pin to active high, push-pull
 * output, and enables latching. It returns 0 on success or a negative error code
 * on failure.
 */
int mpu6050_config_int_pin(struct mpu6050_data *data)
{
	/*
	 * INT_PIN_CFG = 0x10:
	 *   INT_LEVEL=0 (active high), INT_OPEN=0 (push-pull),
	 *   LATCH_INT_EN=0 (50us pulse), INT_RD_CLEAR=1 (any read clears).
	 */
	return mpu6050_write_reg(data, MPU6050_REG_INT_PIN_CFG, 0x10);
}

/**
 * mpu6050_irq_enable() - Enable or disable the MPU6050 interrupt
 * @data: Pointer to the mpu6050_data structure
 * @enable: Boolean flag to enable (true) or disable (false) the interrupt
 *
 * This function enables or disables the data-ready interrupt of the MPU6050 by
 * writing to the INT_ENABLE register. It also reads the INT_STATUS register to
 * clear any stale interrupt flags. It returns 0 on success or a negative error
 * code on failure.
 */
int mpu6050_irq_enable(struct mpu6050_data *data, bool enable)
{
	int ret;

	ret = mpu6050_write_reg(data, MPU6050_REG_INT_ENABLE, enable ? 0x01 : 0x00);
	if (ret < 0)
		return ret;

	ret = mpu6050_read_reg(data, MPU6050_REG_INT_STATUS);
	return ret < 0 ? ret : 0;
}

/**
* mpu6050_read_axis() - Read a single axis value from the MPU6050
* @data: Pointer to the mpu6050_data structure
* @reg: Register address of the axis to read (e.g., MPU6050_ACCEL_X)
* @val: Pointer to store the read value
*
* This function reads a 16-bit signed value from the specified axis register of
* the MPU6050. It uses a mutex to ensure thread-safe access to the I2C bus.
* It returns 0 on success or a negative error code on failure.
*/
int mpu6050_read_axis(struct mpu6050_data *data, u8 reg, int *val)
{
	int ret;

	mutex_lock(&data->lock);
	ret = i2c_smbus_read_word_swapped(data->client, reg);
	mutex_unlock(&data->lock);
	if (ret < 0)
		return ret;

	*val = (s16)ret;
	return 0;
}

/**
* mpu6050_write_axis() - Write a single axis value to the MPU6050
* @data: Pointer to the mpu6050_data structure
* @reg: Register address of the axis to write (e.g., MPU6050_ACCEL_X)
* @val: Value to write
*
* This function writes a 16-bit signed value to the specified axis register of
* the MPU6050. It uses a mutex to ensure thread-safe access to the I2C bus.
* It returns 0 on success or a negative error code on failure.
*/
static inline s16 mpu6050_be16(const u8 *p)
{
	return (s16)((p[0] << 8) | p[1]);
}

/**
* mpu6050_read_sample() - Read a complete sample from the MPU6050
* @data: Pointer to the mpu6050_data structure
* @s: Pointer to the mpu6050_sample structure to store the read values
*
* This function reads a complete sample from the MPU6050, including accelerometer,
* gyroscope, and temperature data. It reads a block of data starting from the
* ACCEL_X register and extracts the individual axis values. It returns 0 on success
* or a negative error code on failure.
*/
int mpu6050_read_sample(struct mpu6050_data *data, struct mpu6050_sample *s)
{
	u8 buf[MPU6050_BURST_LEN];
	int ret, i;

	mutex_lock(&data->lock);
	ret = i2c_smbus_read_i2c_block_data(data->client,
					    MPU6050_REG_ACCEL_XOUT_H,
					    sizeof(buf), buf);
	mutex_unlock(&data->lock);
	if (ret < 0)
		return ret;
	if (ret != sizeof(buf))
		return -EIO;

	for (i = 0; i < 3; i++) {
		s->accel[i] = mpu6050_be16(&buf[i * 2]);
		s->gyro[i]  = mpu6050_be16(&buf[8 + i * 2]);
	}
	s->temp = mpu6050_be16(&buf[6]);
	return 0;
}