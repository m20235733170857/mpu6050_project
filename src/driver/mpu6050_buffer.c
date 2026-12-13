// SPDX-License-Identifier: GPL-2.0
/*
 * mpu6050_buffer.c - glue between the chip and the IIO buffer
 */
#include <linux/interrupt.h>
#include <linux/iio/buffer.h>
#include <linux/iio/iio.h>
#include <linux/iio/trigger.h>
#include <linux/iio/trigger_consumer.h>
#include <linux/iio/triggered_buffer.h>
#include <linux/string.h>

#include "mpu6050.h"

/**
* mpu6050_irq_handler() - Top half of the MPU6050 interrupt handler
* @irq: IRQ number
* @dev_id: Pointer to the mpu6050_data structure
*
* This function is the top half of the interrupt handler for the MPU6050. It is
* called when the data-ready interrupt occurs. It schedules the bottom half of
* the interrupt handler to run in a thread context. It returns IRQ_HANDLED.
*/
static irqreturn_t mpu6050_irq_handler(int irq, void *dev_id)
{
	struct mpu6050_data *data = dev_id;

	iio_trigger_poll(data->trig);
	return IRQ_HANDLED;
}

/**
 * mpu6050_trigger_handler() - Bottom half of the MPU6050 trigger handler
 * @irq: IRQ number
 * @p: Pointer to the poll function structure
 *
 * This function is the bottom half of the trigger handler for the MPU6050. It is
 * called in a thread context when the data-ready interrupt occurs. It reads a
 * complete sample from the MPU6050 and pushes it to the IIO buffer. It returns
 * IRQ_HANDLED.
 */
static irqreturn_t mpu6050_trigger_handler(int irq, void *p)
{
	struct iio_poll_func *pf = p;
	struct iio_dev *indio_dev = pf->indio_dev;
	struct mpu6050_data *data = iio_priv(indio_dev);
	struct mpu6050_sample sample;
	struct {
		s16 channels[6];	/* accel XYZ, gyro XYZ */
		s64 ts __aligned(8);
	} scan;
	int ret;

	memset(&scan, 0, sizeof(scan));
	ret = mpu6050_read_sample(data, &sample);
	if (ret < 0)
		goto done;

	memcpy(&scan.channels[0], sample.accel, sizeof(sample.accel));
	memcpy(&scan.channels[3], sample.gyro, sizeof(sample.gyro));

	iio_push_to_buffers_with_timestamp(indio_dev, &scan, pf->timestamp);

done:
	iio_trigger_notify_done(indio_dev->trig);
	return IRQ_HANDLED;
}

/**
 * mpu6050_set_trigger_state() - Enable or disable the MPU6050 trigger
 * @trig: Pointer to the IIO trigger structure
 * @state: Boolean flag to enable (true) or disable (false) the trigger
 *
 * This function is called by the IIO core to enable or disable the trigger for
 * the MPU6050. It enables or disables the data-ready interrupt on the MPU6050
 * accordingly. It returns 0 on success or a negative error code on failure.
 */
static int mpu6050_set_trigger_state(struct iio_trigger *trig, bool state)
{
	struct iio_dev *indio_dev = iio_trigger_get_drvdata(trig);
	struct mpu6050_data *data = iio_priv(indio_dev);

	return mpu6050_irq_enable(data, state);
}

static const struct iio_trigger_ops mpu6050_trigger_ops = {
	.set_trigger_state = mpu6050_set_trigger_state,
};

static const unsigned long mpu6050_scan_masks[] = { 0x3f, 0 };

/**
* mpu6050_buffer_setup() - Set up the IIO buffer and trigger for the MPU6050
* @indio_dev: Pointer to the IIO device structure
*
* This function sets up the IIO buffer and trigger for the MPU6050. It allocates
* a trigger, registers it, sets up the triggered buffer, and requests the IRQ.
* It returns 0 on success or a negative error code on failure.
*/
int mpu6050_buffer_setup(struct iio_dev *indio_dev)
{
	struct mpu6050_data *data = iio_priv(indio_dev);
	struct device *dev = &data->client->dev;
	int irq = data->client->irq;
	int ret;

	if (irq <= 0) {
		dev_err(dev, "No IRQ in device tree\n");
		return -ENODEV;
	}
	dev_info(dev, "IRQ number: %d\n", irq);

	data->trig = devm_iio_trigger_alloc(dev, "%s-dev%d", indio_dev->name,
					    iio_device_id(indio_dev));
	if (!data->trig)
		return -ENOMEM;

	data->trig->ops = &mpu6050_trigger_ops;
	iio_trigger_set_drvdata(data->trig, indio_dev);

	ret = devm_iio_trigger_register(dev, data->trig);
	if (ret) {
		dev_err(dev, "Failed to register trigger: %d\n", ret);
		return ret;
	}

	indio_dev->trig = iio_trigger_get(data->trig);
	indio_dev->available_scan_masks = mpu6050_scan_masks;

	ret = devm_iio_triggered_buffer_setup(dev, indio_dev,
					      iio_pollfunc_store_time,
					      mpu6050_trigger_handler, NULL);
	if (ret < 0) {
		dev_err(dev, "Failed to set up triggered buffer: %d\n", ret);
		return ret;
	}

	ret = devm_request_irq(dev, irq, mpu6050_irq_handler,
			       IRQF_TRIGGER_NONE, "mpu6050_irq", data);
	if (ret < 0) {
		dev_err(dev, "Failed to request IRQ: %d\n", ret);
		return ret;
	}
	return 0;
}