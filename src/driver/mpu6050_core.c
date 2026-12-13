// SPDX-License-Identifier: GPL-2.0
/*
 * mpu6050_core.c - MPU6050 IIO driver for Raspberry Pi 5
 *
 * Linux-side registration: i2c_driver, device tree match, IIO device and
 * channel description, sysfs callbacks. Chip access lives in mpu6050_i2c.c,
 * interrupt/buffer plumbing in mpu6050_buffer.c.
 */
#include <linux/gpio/consumer.h>
#include <linux/iio/iio.h>
#include <linux/module.h>
#include <linux/of.h>

#include "mpu6050.h"

#define MPU6050_MOD_CHAN(_type, _mod, _reg, _idx) {			    \                                                \
	.type = (_type),						                    \
	.modified = 1,							                    \
	.channel2 = (_mod),						                    \
	.address = (_reg),						                    \
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),			    \
	.info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE),		\
	.info_mask_shared_by_all = BIT(IIO_CHAN_INFO_SAMP_FREQ),	\
	.scan_index = (_idx),						                \
	.scan_type = {							                    \
		.sign = 's',						                    \
		.realbits = 16,						                    \
		.storagebits = 16,					                    \
		.endianness = IIO_CPU,					                \
	},								                            \
}

static const struct iio_chan_spec mpu6050_channels[] = {
	MPU6050_MOD_CHAN(IIO_ACCEL,	IIO_MOD_X, MPU6050_REG_ACCEL_XOUT_H, 0),
	MPU6050_MOD_CHAN(IIO_ACCEL,	IIO_MOD_Y, MPU6050_REG_ACCEL_YOUT_H, 1),
	MPU6050_MOD_CHAN(IIO_ACCEL,	IIO_MOD_Z, MPU6050_REG_ACCEL_ZOUT_H, 2),
	MPU6050_MOD_CHAN(IIO_ANGL_VEL,	IIO_MOD_X, MPU6050_REG_GYRO_XOUT_H,  3),
	MPU6050_MOD_CHAN(IIO_ANGL_VEL,	IIO_MOD_Y, MPU6050_REG_GYRO_YOUT_H,  4),
	MPU6050_MOD_CHAN(IIO_ANGL_VEL,	IIO_MOD_Z, MPU6050_REG_GYRO_ZOUT_H,  5),
	{
		.type = IIO_TEMP,
		.address = MPU6050_REG_TEMP_OUT_H,
		.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
		.info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE) |
					    BIT(IIO_CHAN_INFO_OFFSET),
		.scan_index = -1,
	},
	IIO_CHAN_SOFT_TIMESTAMP(6),
};

/**
 * mpu6050_read_raw() - Read raw sensor data or channel configuration
 * @indio_dev: IIO device instance
 * @chan: IIO channel specification to read from
 * @val: First return value component
 * @val2: Second return value component (used for fractional formats)
 * @mask: Bitmask specifying the type of info requested (raw, scale, etc.)
 *
 * Handles sysfs read requests from userspace for raw axis/temperature values,
 * scaling factors, temperature offset, and current sampling frequency.
 *
 * Return: IIO_VAL_* type constant on success, or a negative errno on failure.
 */
static int mpu6050_read_raw(struct iio_dev *indio_dev,
			    struct iio_chan_spec const *chan,
			    int *val, int *val2, long mask)
{
	struct mpu6050_data *data = iio_priv(indio_dev);
	int ret;

	switch (mask) {
	case IIO_CHAN_INFO_RAW:
		ret = iio_device_claim_direct_mode(indio_dev);
		if (ret)
			return ret;
		ret = mpu6050_read_axis(data, chan->address, val);
		iio_device_release_direct_mode(indio_dev);
		return ret ? ret : IIO_VAL_INT;

	case IIO_CHAN_INFO_SCALE:
		switch (chan->type) {
		case IIO_ACCEL:
			*val = 0;
			*val2 = MPU6050_ACCEL_SCALE_NANO;
			return IIO_VAL_INT_PLUS_NANO;
		case IIO_ANGL_VEL:
			*val = 0;
			*val2 = MPU6050_GYRO_SCALE_NANO;
			return IIO_VAL_INT_PLUS_NANO;
		case IIO_TEMP:
			*val = 2;
			*val2 = MPU6050_TEMP_SCALE_MICRO;
			return IIO_VAL_INT_PLUS_MICRO;
		default:
			return -EINVAL;
		}

	case IIO_CHAN_INFO_OFFSET:
		if (chan->type != IIO_TEMP)
			return -EINVAL;
		*val = MPU6050_TEMP_OFFSET;
		return IIO_VAL_INT;

	case IIO_CHAN_INFO_SAMP_FREQ:
		*val = data->sample_hz;
		return IIO_VAL_INT;

	default:
		return -EINVAL;
	}
}

/**
 * mpu6050_write_raw() - Write raw sensor data or channel configuration
 * @indio_dev: IIO device instance
 * @chan: IIO channel specification to write to
 * @val: First value component
 * @val2: Second value component (used for fractional formats)
 * @mask: Bitmask specifying the type of info to write (raw, scale, etc.)
 *
 * Handles sysfs write requests from userspace for sampling frequency.
 *
 * Return: 0 on success, or a negative errno on failure.
 */
static int mpu6050_write_raw(struct iio_dev *indio_dev,
			     struct iio_chan_spec const *chan,
			     int val, int val2, long mask)
{
	struct mpu6050_data *data = iio_priv(indio_dev);

	switch (mask) {
	case IIO_CHAN_INFO_SAMP_FREQ:
		if (val < MPU6050_MIN_SAMPLE_HZ || val > MPU6050_MAX_SAMPLE_HZ)
			return -EINVAL;
		return mpu6050_set_sample_rate(data, val);
	default:
		return -EINVAL;
	}
}

/**
    * mpu6050_info - IIO device info structure
 */
static const struct iio_info mpu6050_info = {
	.read_raw = mpu6050_read_raw,
	.write_raw = mpu6050_write_raw,
};

/**
 * mpu6050_power_off_action() - Callback to power off the MPU6050 on device unbind
 * @arg: Pointer to the mpu6050_data structure
 *
 * This function is registered as a devm_add_action callback to ensure that the
 * MPU6050 is powered off when the IIO device is unbound or removed. It calls
 * the mpu6050_power_off() function to perform the actual power-off sequence.
 */
static void mpu6050_power_off_action(void *arg)
{
	mpu6050_power_off(arg);
}

/**
 * mpu6050_probe() - Probe function for the MPU6050 IIO driver
 * @client: Pointer to the I2C client structure
 *
 * This function is called when the I2C device is detected. It allocates and
 * initializes the IIO device, checks the MPU6050 chip ID, configures the
 * hardware, sets up interrupts and buffers, and registers the IIO device.
 *
 * Return: 0 on success, or a negative errno on failure.
 */

static int mpu6050_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct mpu6050_data *data;
	struct iio_dev *indio_dev;
	struct gpio_desc *int_gpio;
	int ret;

	dev_info(dev, "probe, addr=0x%02x\n", client->addr);

	indio_dev = devm_iio_device_alloc(dev, sizeof(*data));
	if (!indio_dev)
		return -ENOMEM;

	data = iio_priv(indio_dev);
	data->client = client;
	mutex_init(&data->lock);
	i2c_set_clientdata(client, indio_dev);

	/* Layer 2: talk to the chip */
	ret = mpu6050_check_id(data);
	if (ret)
		return ret;

	ret = mpu6050_hw_init(data);
	if (ret)
		return ret;

	/* Put the chip back to sleep on unbind (runs after IIO unregister) */
	ret = devm_add_action_or_reset(dev, mpu6050_power_off_action, data);
	if (ret)
		return ret;

	/* Layer 1: describe the IIO device */
	indio_dev->name = "mpu6050";
	indio_dev->info = &mpu6050_info;
	indio_dev->channels = mpu6050_channels;
	indio_dev->num_channels = ARRAY_SIZE(mpu6050_channels);
	indio_dev->modes = INDIO_DIRECT_MODE;	/* buffer mode added by buffer setup */

	/* Claim the INT pin described in the device tree (RP1 needs this) */
	int_gpio = devm_gpiod_get(dev, "interrupt", GPIOD_IN);
	if (IS_ERR(int_gpio)) {
		dev_err(dev, "Failed to get INT gpio: %ld\n", PTR_ERR(int_gpio));
		return PTR_ERR(int_gpio);
	}

	ret = mpu6050_config_int_pin(data);
	if (ret < 0) {
		dev_err(dev, "Failed to configure INT pin: %d\n", ret);
		return ret;
	}

	/* Layer 3: IRQ + trigger + triggered buffer */
	ret = mpu6050_buffer_setup(indio_dev);
	if (ret)
		return ret;

	ret = devm_iio_device_register(dev, indio_dev);
	if (ret < 0) {
		dev_err(dev, "Failed to register IIO device: %d\n", ret);
		return ret;
	}

	dev_info(dev, "IIO device registered\n");
	return 0;
}

/**
    * mpu6050_of_match - Device tree match table for the MPU6050 driver
    *
    * This table is used to match the driver with compatible devices described in
    * the device tree. The compatible string "mydriver,mpu6050" should be present
    * in the device tree node for the MPU6050 sensor.
    */
static const struct of_device_id mpu6050_of_match[] = {
	{ .compatible = "mydriver,mpu6050", },
	{ }
};

MODULE_DEVICE_TABLE(of, mpu6050_of_match);

/**
 * mpu6050_driver - I2C driver structure for the MPU6050
 *
 * This structure defines the I2C driver for the MPU6050 sensor. It specifies the
 * driver's name, device tree match table, and probe function. The module_i2c_driver
 * macro registers this driver with the I2C subsystem.
 */
static struct i2c_driver mpu6050_driver = {
	.driver = {
		.name = "mpu6050_iio",
		.of_match_table = mpu6050_of_match,
	},
	.probe = mpu6050_probe,
};

module_i2c_driver(mpu6050_driver);

MODULE_AUTHOR("m2023");
MODULE_DESCRIPTION("MPU6050 IIO driver");
MODULE_LICENSE("GPL");