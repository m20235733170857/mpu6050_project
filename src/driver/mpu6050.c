/*
 * mpu6050_iio.c - MPU6050 IIO driver for Raspberry Pi 5
 */

#include<linux/module.h>
#include<linux/i2c.h>
#include<linux/of.h>
#include<linux/iio/iio.h>
#include<linux/mutex.h>
#include<linux/gpio/consumer.h>
#include<linux/iio/buffer.h>
#include<linux/iio/trigger.h>
#include<linux/iio/trigger_consumer.h>
#include <linux/iio/triggered_buffer.h>
#include <linux/iio/trigger_consumer.h>




typedef struct mpu6050_data {
    struct i2c_client *client;
    struct mutex lock;
    s16 accel[3];
    s16 gyro[3];
    struct iio_dev *indio_dev;
    struct iio_trigger *trig;
}mpu6050_data;

static const struct iio_chan_spec mpu6050_channels[] = {
    /* Accelerometer channels */
    {
        .type = IIO_ACCEL,
        .channel2 = IIO_MOD_X,
        .modified = 1,
        .address = MPU6050_ACCEL_XOUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = 0,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_BE,
        },
    },
    {
        .type = IIO_ACCEL,
        .channel2 = IIO_MOD_Y,
        .modified = 1,
        .address = MPU6050_ACCEL_YOUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = 1,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_BE,
        },  
    },
    {
        .type = IIO_ACCEL,
        .channel2 = IIO_MOD_Z,
        .modified = 1,
        .address = MPU6050_ACCEL_ZOUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = 2,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_BE,
        },
    },
    /* Gyroscope channels */
    {
        .type = IIO_ANGL_VEL,
        .channel2 = IIO_MOD_X,
        .modified = 1,
        .address = MPU6050_GYRO_XOUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = 3,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_BE,
        },
    },
    {
        .type = IIO_ANGL_VEL,
        .channel2 = IIO_MOD_Y,
        .modified = 1,
        .address = MPU6050_GYRO_YOUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = 4,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_BE,
        },
    },
    {
        .type = IIO_ANGL_VEL,
        .channel2 = IIO_MOD_Z,
        .modified = 1,
        .address = MPU6050_GYRO_ZOUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = 5,
        .scan_type = {
            .sign = 's',
            .realbits = 16,
            .storagebits = 16,
            .endianness = IIO_BE,
        },
    },
    /* Temperature channel */
    {
        .type = IIO_TEMP,
        .address = MPU6050_TEMP_OUT_H,
        .info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
        .scan_index = -1,
    },

    IIO_CHAN_SOFT_TIMESTAMP(6)
};

static int mpu6050_read_raw(struct iio_dev *indio_dev, struct iio_chan_spec const *chan, int *val, int *val2, long mask) {
    struct mpu6050_data *data = iio_priv(indio_dev);


    switch (mask) {
        case IIO_CHAN_INFO_RAW:
            mutex_lock(&data->lock);
            if(chan->type == IIO_ACCEL) {
                *val = data->accel[chan->channel2 - IIO_MOD_X];
            } else if(chan->type == IIO_ANGL_VEL) {
                *val = data->gyro[chan->channel2 - IIO_MOD_X];
            }
            mutex_unlock(&data->lock);
            return IIO_VAL_INT;
        default:
            return -EINVAL;
    }
}

static const struct iio_info mpu6050_info = {
    .read_raw = mpu6050_read_raw,
};


static irqreturn_t mpu6050_irq_handler(int irq, void *dev_id) {
    struct mpu6050_data *data = dev_id;
    
    if (data->trig) {
        iio_trigger_poll(data->trig);
    }
    
    return IRQ_HANDLED;
}

static irqreturn_t mpu6050_irq_thread(int irq, void *p) {
    struct iio_poll_func *pf = p;
    struct iio_dev *indio_dev = pf->indio_dev;
    struct mpu6050_data *data = iio_priv(indio_dev);

    struct {
        s16 channels[6]; // 6個通道(accel+gyro)
        s64 ts __attribute__((aligned(8)));
    }scan;
    
    int ret;

    mutex_lock(&data->lock);

    // read accelerometer data
    ret = i2c_smbus_read_word_swapped(data->client, MPU6050_ACCEL_XOUT_H);
    if(ret < 0) goto out;
    scan.channels[0] = (s16)ret;
    data->accel[0] = scan.channels[0];

    ret = i2c_smbus_read_word_swapped(data->client, MPU6050_ACCEL_YOUT_H);
    if(ret < 0) goto out;
    scan.channels[1] = (s16)ret;
    data->accel[1] = scan.channels[1];

    ret = i2c_smbus_read_word_swapped(data->client, MPU6050_ACCEL_ZOUT_H);
    if(ret < 0) goto out;
    scan.channels[2] = (s16)ret;
    data->accel[2] = scan.channels[2];
    
    // read gyroscope data
    ret = i2c_smbus_read_word_swapped(data->client, MPU6050_GYRO_XOUT_H);
    if(ret < 0) goto out;
    scan.channels[3] = (s16)ret;
    data->gyro[0] = scan.channels[3];

    ret = i2c_smbus_read_word_swapped(data->client, MPU6050_GYRO_YOUT_H);
    if(ret < 0) goto out;
    scan.channels[4] = (s16)ret;
    data->gyro[1] = scan.channels[4];

    ret = i2c_smbus_read_word_swapped(data->client, MPU6050_GYRO_ZOUT_H);
    if(ret < 0) goto out;
    scan.channels[5] = (s16)ret;
    data->gyro[2] = scan.channels[5];

    mutex_unlock(&data->lock);

    i2c_smbus_read_byte_data(data->client, MPU6050_REG_INT_STATUS);

    // 讀取INT_STATUS確認是否有data ready interrupt
    i2c_smbus_read_byte_data(data->client, MPU6050_REG_INT_STATUS);
    
    // 將數據推送到IIO buffer，並附加timestamp
    iio_push_to_buffers_with_timestamp(indio_dev, &scan, iio_get_time_ns(indio_dev));
    
    // 通知trigger完成
    iio_trigger_notify_done(indio_dev->trig);
    return IRQ_HANDLED;

out:
    mutex_unlock(&data->lock);
    iio_trigger_notify_done(indio_dev->trig);
    return IRQ_HANDLED;
}

static int mpu6050_probe(struct i2c_client *client) {
    
    struct mpu6050_data *data;
    struct iio_dev *indio_dev;
    int ret;
    
    dev_info(&client->dev, "MPU6050 probe called, addr=0x%02x\n", client->addr);

    // 檢查WHO_AM_I寄存器
    ret = i2c_smbus_read_byte_data(client, MPU6050_WHO_AM_I_REG);
    if(ret < 0) {
        dev_err(&client->dev, "Failed to read WHO_AM_I register: %d\n", ret);
        return ret;
    }
    if(ret != 0x68) {
        dev_err(&client->dev, "Unexpected WHO_AM_I value: 0x%02x\n", ret);
        return -ENODEV;
    }
    dev_info(&client->dev, "MPU6050 WHO_AM_I register value: 0x%02x\n", ret);

    //產生一個標準的 IIO 設備結構，並分配私有數據空間
    indio_dev = devm_iio_device_alloc(&client->dev, sizeof(struct mpu6050_data));
    if(!indio_dev) {
        dev_err(&client->dev, "Failed to allocate IIO device\n");
        return -ENOMEM;
    }

    data = iio_priv(indio_dev);
    data->indio_dev = indio_dev;

    data->client = client;
    mutex_init(&data->lock);
    i2c_set_clientdata(client, indio_dev);

    indio_dev->info = &mpu6050_info;
    indio_dev->name = "mpu6050";
    indio_dev->channels = mpu6050_channels;
    indio_dev->num_channels = ARRAY_SIZE(mpu6050_channels); 
    indio_dev->modes = INDIO_DIRECT_MODE | INDIO_BUFFER_SOFTWARE;

    ret = i2c_smbus_write_byte_data(client, MPU6050_REG_PWR_MGMT_1, 0x00);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to wake up MPU6050: %d\n", ret);
        return -ENODEV;
    }

    // 設定 DLPF (Digital Low Pass Filter)
    ret = i2c_smbus_write_byte_data(client, CONFIG, 0x06);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to set DLPF: %d\n", ret);
        return -ENODEV;
    }

    // 設定Sample Rate Divider：SMPLRT_DIV = 99, Sample Rate = 1kHz / (1 + 99) = 10Hz
    ret = i2c_smbus_write_byte_data(client, SMPLRT_DIV, 99);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to set sample rate divider: %d\n", ret);
        return -ENODEV;
    }
    dev_info(&client->dev, "Sample rate set to 10Hz\n");

    // 設定interruot pin and enable data ready interrupt
    struct gpio_desc *int_gpio;
    int_gpio = devm_gpiod_get(&client->dev, "interrupt", GPIOD_IN);
    if (IS_ERR(int_gpio)) {
        dev_err(&client->dev, "Failed to get INT gpio: %ld\n",
                PTR_ERR(int_gpio));
        return PTR_ERR(int_gpio);
    }
    dev_info(&client->dev, "INT GPIO acquired\n");

    // 設定MPU6050的interrupt pin為active high, push-pull, 並啟用data ready interrupt
    ret = i2c_smbus_write_byte_data(client, MPU6050_REG_INT_PIN_CFG, 0x10);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to configure interrupt pin: %d\n", ret);
        return -ENODEV;
    }

    // 讀取INT_PIN_CFG寄存器確認設定
    ret = i2c_smbus_read_byte_data(client, MPU6050_REG_INT_PIN_CFG);
    dev_info(&client->dev, "MPU6050 INT_PIN_CFG register value: 0x%02x\n", ret);
    
    // 啟用data ready interrupt
    ret = i2c_smbus_write_byte_data(client, MPU6050_REG_INT_ENABLE, 0x01);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to configure interrupt: %d\n", ret);
        return -ENODEV;
    }

    // 讀取INT_ENABLE確認設定
    ret = i2c_smbus_read_byte_data(client, MPU6050_REG_INT_ENABLE);
    dev_info(&client->dev, "MPU6050 INT_ENABLE register value: 0x%02x\n", ret);

    // 讀取INT_STATUS確認是否有interrupt
    ret = i2c_smbus_read_byte_data(client, MPU6050_REG_INT_STATUS);
    dev_info(&client->dev, "MPU6050 INT_STATUS register value: 0x%02x\n", ret);

    //Get IRQ number from device tree
    int irq = client->irq;
    if (irq > 0) {
        dev_info(&client->dev, "MPU6050 IRQ Number: %d\n", irq);
    } else {
        dev_info(&client->dev, "MPU6050 has no IRQ\n");
        return -ENODEV;
    }

    // 創建並註冊IIO trigger
    data->trig = devm_iio_trigger_alloc(&client->dev, "%s-dev%d", indio_dev->name, iio_device_id(indio_dev));
    if (!data->trig) {
        dev_err(&client->dev, "Failed to allocate IIO trigger\n");
        return -ENOMEM;
    }

    // 設定trigger的操作函數，這裡我們使用默認的trigger handler，因為我們在IRQ handler中直接調用iio_trigger_poll
    ret = devm_iio_trigger_register(&client->dev, data->trig);
    if (ret) {
        dev_err(&client->dev, "Failed to register trigger: %d\n", ret);
        return ret;
    }

    // 設定triggered buffer，使用mpu6050_irq_thread來讀取數據
    ret = devm_iio_triggered_buffer_setup(&client->dev, indio_dev, iio_pollfunc_store_time, mpu6050_irq_thread, NULL);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to setup triggered buffer: %d\n", ret);
        return ret;
    }

    // Request IRQ and register handler
    ret = devm_request_irq(&client->dev, irq, mpu6050_irq_handler, IRQF_TRIGGER_NONE, "mpu6050_irq", data);
    if (ret < 0) {
        dev_err(&client->dev, "Failed to request IRQ: %d\n", ret);
        return ret;
    }
    dev_info(&client->dev, "MPU6050 IRQ handler registered successfully\n");

    // 將trigger與IIO設備關聯
    ret = devm_iio_device_register(&client->dev, indio_dev);
    if (ret < 0) { 
        dev_err(&client->dev, "Failed to register IIO device: %d\n", ret);
        return ret;
    }
    dev_info(&client->dev, "MPU6050 IIO device registered successfully\n");
    
    return 0;
}


static void mpu6050_remove(struct i2c_client *client) {
    dev_info(&client->dev, "MPU6050 remove called\n");
}

static const struct of_device_id mpu6050_of_match[] = {
    { .compatible = "mydriver,mpu6050", },
    { }
};
MODULE_DEVICE_TABLE(of, mpu6050_of_match);

static struct i2c_driver mpu6050_driver = {
    .driver = {
        .name = "mpu6050_iio",
        .of_match_table = mpu6050_of_match,
    },
    .probe = mpu6050_probe,
    .remove = mpu6050_remove,
};

module_i2c_driver(mpu6050_driver);

MODULE_AUTHOR("m2023");
MODULE_DESCRIPTION("MPU6050 IIO driver");
MODULE_LICENSE("GPL");