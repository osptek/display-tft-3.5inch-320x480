// SPDX-License-Identifier: GPL-2.0-only
/*
 * AXS15231 Capacitive Touchscreen Driver (Single Touch Version)
 *
 *
 * Optional reset and interrupt GPIOs via Device Tree.
 * If no IRQ is provided, the driver falls back to 10ms polling.
 *
 * Single point touch only.
 *
 * This example is from the open-source sharing by engineers of Yuying Optoelectronics (鱼鹰光电)
 * on Github.com/osptek. Welcome to provide improvement suggestions.
 *
 * 本例程来源于鱼鹰光电的工程师的开源分享 Github.com/osptek，欢迎提出改进意见
 */

#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/input/mt.h>
#include <linux/input/touchscreen.h>
#include <linux/interrupt.h>
#include <linux/module.h>
#include <linux/slab.h>

#define AXS15231_TS_NAME                "axs15231_touch"

#define AXS15231_MAX_TOUCHES            2
#define AXS15231_TOUCH_STRIDE           6
#define AXS15231_TOUCH_HEADER_LEN       2
#define AXS15231_BUF_SIZE               (AXS15231_TOUCH_HEADER_LEN + \
                                         AXS15231_MAX_TOUCHES * AXS15231_TOUCH_STRIDE)

#define AXS15231_DEFAULT_X_RES          320
#define AXS15231_DEFAULT_Y_RES          480
#define AXS15231_POLL_INTERVAL_MS       17

/* 触控数据位域结构体 */
struct touch_record_struct {
	u8 gesture;
	u8 num;
	u8 x_h : 4;
	u8 dummy1 : 2;
	u8 event : 2;
	u8 x_l;
	u8 y_h : 4;
	u8 dummy2 : 4;
	u8 y_l;
} __packed;

struct axs15231_ts_data {
	struct i2c_client *client;
	struct input_dev *input;
	struct touchscreen_properties prop;
	struct mutex lock;
	char name[64];
	bool suspended;
	u8 buf[AXS15231_BUF_SIZE];
};

/*
 * 发送 11 字节读取指令，随后读取坐标数据
 */
static int axs15231_read_touch_raw(struct axs15231_ts_data *ts, void *buf, u16 len)
{
	struct i2c_client *client = ts->client;
	u8 read_cmd[11] = {
		0xb5, 0xab, 0xa5, 0x5a, 0x00, 0x00,
		(u8)(len >> 8), (u8)(len & 0xff),
		0x00, 0x00, 0x00
	};
	struct i2c_msg msg[] = {
		{
			.addr  = client->addr,
			.flags = 0,
			.len   = sizeof(read_cmd),
			.buf   = read_cmd,
		},
		{
			.addr  = client->addr,
			.flags = I2C_M_RD,
			.len   = len,
			.buf   = buf,
		},
	};
	int ret;

	ret = i2c_transfer(client->adapter, msg, ARRAY_SIZE(msg));
	if (ret != ARRAY_SIZE(msg))
		return ret < 0 ? ret : -EIO;

	return 0;
}

static void axs15231_report_all_up(struct axs15231_ts_data *ts)
{
	int i;

	for (i = 0; i < AXS15231_MAX_TOUCHES; i++) {
		input_mt_slot(ts->input, i);
		input_mt_report_slot_state(ts->input, MT_TOOL_FINGER, false);
	}

	input_mt_sync_frame(ts->input);
	input_sync(ts->input);
}

static int axs15231_report_touch_data(struct axs15231_ts_data *ts)
{
	struct device *dev = &ts->client->dev;
	struct touch_record_struct *records;
	u8 num_touches;
	int ret;
	int i;

	ret = axs15231_read_touch_raw(ts, ts->buf, sizeof(ts->buf));
	if (ret) {
		dev_warn_ratelimited(dev, "failed to read touch data: %d\n", ret);
		return ret;
	}

	records = (struct touch_record_struct *)ts->buf;
	num_touches = records->num;

	if (num_touches > AXS15231_MAX_TOUCHES)
		num_touches = AXS15231_MAX_TOUCHES;

	for (i = 0; i < AXS15231_MAX_TOUCHES; i++) {
		struct touch_record_struct *pt = &records[i];
		u16 x, y;

		input_mt_slot(ts->input, i);

		/* 无触摸点按下时释放 slot */
		if (i >= num_touches || num_touches == 0) {
			input_mt_report_slot_state(ts->input, MT_TOOL_FINGER, false);
			continue;
		}

		/* 坐标解包计算 */
		x = ((u16)(pt->x_h & 0x0f) << 8) | pt->x_l;
		y = ((u16)(pt->y_h & 0x0f) << 8) | pt->y_l;

		input_mt_report_slot_state(ts->input, MT_TOOL_FINGER, true);
		touchscreen_report_pos(ts->input, &ts->prop, x, y, true);
	}

	input_mt_sync_frame(ts->input);
	input_sync(ts->input);

	return 0;
}

static void axs15231_poll(struct input_dev *input)
{
	struct axs15231_ts_data *ts = input_get_drvdata(input);

	mutex_lock(&ts->lock);
	if (!ts->suspended)
		axs15231_report_touch_data(ts);
	mutex_unlock(&ts->lock);
}

static irqreturn_t axs15231_irq_thread(int irq, void *dev_id)
{
	struct axs15231_ts_data *ts = dev_id;

	mutex_lock(&ts->lock);
	if (!ts->suspended)
		axs15231_report_touch_data(ts);
	mutex_unlock(&ts->lock);

	return IRQ_HANDLED;
}

static int axs15231_probe(struct i2c_client *client, const struct i2c_device_id *id)
{
	struct device *dev = &client->dev;
	struct axs15231_ts_data *ts;
	struct input_dev *input;
	int ret;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
		return dev_err_probe(dev, -EIO, "I2C transfers not supported\n");

	ts = devm_kzalloc(dev, sizeof(*ts), GFP_KERNEL);
	if (!ts)
		return -ENOMEM;

	input = devm_input_allocate_device(dev);
	if (!input)
		return -ENOMEM;

	ts->client = client;
	ts->input = input;
	mutex_init(&ts->lock);
	i2c_set_clientdata(client, ts);

	snprintf(ts->name, sizeof(ts->name), "%s AXS15231 Touchscreen", dev_name(dev));
	input->name = ts->name;
	input->id.bustype = BUS_I2C;
	input->dev.parent = dev;
	input_set_drvdata(input, ts);

	/* 默认分辨率 320x480 */
	input_set_abs_params(input, ABS_MT_POSITION_X, 0, AXS15231_DEFAULT_X_RES - 1, 0, 0);
	input_set_abs_params(input, ABS_MT_POSITION_Y, 0, AXS15231_DEFAULT_Y_RES - 1, 0, 0);

	/* 解析 DTS 属性 (touchscreen-size-x/y, inverted, swapped 等) */
	touchscreen_parse_properties(input, true, &ts->prop);

	ret = input_mt_init_slots(input, AXS15231_MAX_TOUCHES,
				  INPUT_MT_DIRECT | INPUT_MT_DROP_UNUSED);
	if (ret)
		return dev_err_probe(dev, ret, "failed to initialize MT slots\n");

	/* 可选中断引脚：DTS 提供了 IRQ 则使用中断，否则自动降级为 Polling 轮询 */
	if (client->irq > 0) {
		ret = devm_request_threaded_irq(dev, client->irq, NULL,
						axs15231_irq_thread,
						IRQF_ONESHOT | IRQF_TRIGGER_FALLING,
						client->name, ts);
		if (ret)
			return dev_err_probe(dev, ret, "failed to request IRQ\n");
		dev_info(dev, "using interrupt mode (IRQ %d)\n", client->irq);
	} else {
		ret = input_setup_polling(input, axs15231_poll);
		if (ret)
			return dev_err_probe(dev, ret, "failed to set up polling\n");

		input_set_poll_interval(input, AXS15231_POLL_INTERVAL_MS);
		dev_info(dev, "using polling mode (%d ms)\n", AXS15231_POLL_INTERVAL_MS);
	}

	ret = input_register_device(input);
	if (ret)
		return dev_err_probe(dev, ret, "failed to register input device\n");

	dev_info(dev, "AXS15231 touchscreen registered successfully\n");

	return 0;
}

static int axs15231_suspend(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct axs15231_ts_data *ts = i2c_get_clientdata(client);
	bool wakeup = device_may_wakeup(dev);

	if (client->irq) {
		if (wakeup)
			enable_irq_wake(client->irq);
		else
			disable_irq(client->irq);
	}

	mutex_lock(&ts->lock);
	ts->suspended = true;
	axs15231_report_all_up(ts);
	mutex_unlock(&ts->lock);

	return 0;
}

static int axs15231_resume(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct axs15231_ts_data *ts = i2c_get_clientdata(client);
	bool wakeup = device_may_wakeup(dev);

	mutex_lock(&ts->lock);
	ts->suspended = false;
	mutex_unlock(&ts->lock);

	if (client->irq) {
		if (wakeup)
			disable_irq_wake(client->irq);
		else
			enable_irq(client->irq);
	}

	return 0;
}

static DEFINE_SIMPLE_DEV_PM_OPS(axs15231_pm_ops, axs15231_suspend, axs15231_resume);

static const struct i2c_device_id axs15231_id[] = {
	{ "axs15231_touch", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, axs15231_id);

static const struct of_device_id axs15231_of_match[] = {
	{ .compatible = "axs,axs15231-touch" },
	{ }
};
MODULE_DEVICE_TABLE(of, axs15231_of_match);

static struct i2c_driver axs15231_driver = {
	.probe    = axs15231_probe,
	.id_table = axs15231_id,
	.driver = {
		.name           = AXS15231_TS_NAME,
		.of_match_table = axs15231_of_match,
		.pm             = pm_sleep_ptr(&axs15231_pm_ops),
		.probe_type     = PROBE_PREFER_ASYNCHRONOUS,
	},
};
module_i2c_driver(axs15231_driver);

MODULE_AUTHOR("Custom Driver");
MODULE_DESCRIPTION("AXS15231 Touchscreen Driver for RK3506");
MODULE_LICENSE("GPL");
