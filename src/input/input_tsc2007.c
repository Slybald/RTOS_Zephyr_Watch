/* SPDX-License-Identifier: Apache-2.0 */

#define DT_DRV_COMPAT ti_tsc2007

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/input/input.h>
#include <zephyr/input/input_touch.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(tsc2007, CONFIG_INPUT_LOG_LEVEL);

/* Axis swapping/inversion for UI alignment belongs to the Zephyr lvgl_pointer
 * pseudo-device. This driver only reports calibrated panel coordinates.
 */

#define TSC2007_FUNC_TEMP0 0x00U
#define TSC2007_FUNC_X     0x0CU
#define TSC2007_FUNC_Y     0x0DU
#define TSC2007_FUNC_Z1    0x0EU
#define TSC2007_FUNC_Z2    0x0FU

#define TSC2007_POWERDOWN_IRQON 0x00U
#define TSC2007_ADON_IRQOFF     0x01U

#define TSC2007_ADC_12BIT 0x00U

#define TSC2007_CONVERSION_DELAY_US 500U
#define TSC2007_ADDR_MIN 0x48U
#define TSC2007_ADDR_MAX 0x4BU
#define TSC2007_STABILITY_DELTA 200U
#define TSC2007_DIAG_LOG_INTERVAL_MS 1500U

struct tsc2007_config {
	struct input_touchscreen_common_config common;
	struct i2c_dt_spec bus;
	struct gpio_dt_spec int_gpio;
	int raw_x_min;
	int raw_y_min;
	uint16_t raw_x_max;
	uint16_t raw_y_max;
	uint16_t pressure_min;
	uint16_t poll_interval_ms;
};

struct tsc2007_data {
	const struct device *dev;
	struct k_work_delayable poll_work;
	struct gpio_callback int_gpio_cb;
	bool pressed;
	int last_error;
	int64_t last_diag_log_ms;
	uint16_t active_addr;
};

INPUT_TOUCH_STRUCT_CHECK(struct tsc2007_config);

static uint32_t tsc2007_abs_diff(uint16_t a, uint16_t b)
{
	return (a >= b) ? (uint32_t)(a - b) : (uint32_t)(b - a);
}

static uint32_t tsc2007_apply_axis_transform(uint32_t value, uint32_t size, bool inverted)
{
	if (size == 0U) {
		return value;
	}

	if (value >= size) {
		value = size - 1U;
	}

	if (!inverted) {
		return value;
	}

	return (size - 1U) - value;
}

static bool tsc2007_raw_value_invalid(uint16_t value)
{
	return value == 0U || value == UINT16_MAX || value == 4095U;
}

static void tsc2007_diag_log(struct tsc2007_data *data, const char *reason,
			     uint16_t z1, uint16_t z2,
			     uint16_t raw_x1, uint16_t raw_y1,
			     uint16_t raw_x2, uint16_t raw_y2)
{
#if defined(CONFIG_APP_TOUCH_DIAG) && CONFIG_APP_TOUCH_DIAG
	int64_t now_ms = k_uptime_get();

	if ((now_ms - data->last_diag_log_ms) < TSC2007_DIAG_LOG_INTERVAL_MS) {
		return;
	}

	data->last_diag_log_ms = now_ms;
	LOG_INF("TSC2007 %s z1=%u z2=%u x1=%u x2=%u y1=%u y2=%u",
		reason, z1, z2, raw_x1, raw_x2, raw_y1, raw_y2);
#else
	ARG_UNUSED(data);
	ARG_UNUSED(reason);
	ARG_UNUSED(z1);
	ARG_UNUSED(z2);
	ARG_UNUSED(raw_x1);
	ARG_UNUSED(raw_y1);
	ARG_UNUSED(raw_x2);
	ARG_UNUSED(raw_y2);
#endif
}

static int tsc2007_read_sample_at(const struct i2c_dt_spec *bus, uint16_t addr,
				  uint8_t func, uint8_t power, uint16_t *value)
{
	uint8_t command = (uint8_t)((func << 4) | (power << 2) | (TSC2007_ADC_12BIT << 1));
	uint8_t rx_buf[2];
	int ret;

	ret = i2c_write(bus->bus, &command, sizeof(command), addr);
	if (ret < 0) {
		return ret;
	}

	k_usleep(TSC2007_CONVERSION_DELAY_US);

	ret = i2c_read(bus->bus, rx_buf, sizeof(rx_buf), addr);
	if (ret < 0) {
		return ret;
	}

	*value = ((uint16_t)rx_buf[0] << 4) | (rx_buf[1] >> 4);
	return 0;
}

static bool tsc2007_probe_address(const struct tsc2007_config *config, uint16_t addr)
{
	struct i2c_dt_spec bus = config->bus;
	uint16_t tmp;

	bus.addr = addr;
	return tsc2007_read_sample_at(&bus, addr, TSC2007_FUNC_TEMP0,
				      TSC2007_POWERDOWN_IRQON, &tmp) == 0;
}

static bool tsc2007_select_active_address(const struct tsc2007_config *config,
					  struct tsc2007_data *data)
{
	static const uint16_t fallback_addrs[] = {
		0x48U,
		0x49U,
		0x4BU,
	};
	uint16_t configured = config->bus.addr;

	if (configured != 0x4AU && tsc2007_probe_address(config, configured)) {
		data->active_addr = configured;
		return true;
	}

	for (size_t i = 0; i < ARRAY_SIZE(fallback_addrs); i++) {
		uint16_t addr = fallback_addrs[i];

		if (addr == configured) {
			continue;
		}

		if (tsc2007_probe_address(config, addr)) {
			data->active_addr = addr;
			return true;
		}
	}

	if (configured == 0x4AU && tsc2007_probe_address(config, configured)) {
		data->active_addr = configured;
		return true;
	}

	return false;
}

static void tsc2007_scan_bus(const struct tsc2007_config *config)
{
	uint8_t command = (uint8_t)((TSC2007_FUNC_TEMP0 << 4) |
				    (TSC2007_POWERDOWN_IRQON << 2) |
				    (TSC2007_ADC_12BIT << 1));

	for (uint8_t addr = TSC2007_ADDR_MIN; addr <= TSC2007_ADDR_MAX; addr++) {
		int ret = i2c_write(config->bus.bus, &command, sizeof(command), addr);

		if (ret == 0) {
			LOG_INF("TSC2007 candidate detected at 0x%02x", addr);
		}
	}
}

static void tsc2007_report_pos(const struct device *dev, uint32_t x, uint32_t y)
{
	const struct input_touchscreen_common_config *cfg = dev->config;
	const uint32_t reported_x_code = cfg->swapped_x_y ? INPUT_ABS_Y : INPUT_ABS_X;
	const uint32_t reported_y_code = cfg->swapped_x_y ? INPUT_ABS_X : INPUT_ABS_Y;
	const uint32_t reported_x = tsc2007_apply_axis_transform(x, cfg->screen_width,
								 cfg->inverted_x);
	const uint32_t reported_y = tsc2007_apply_axis_transform(y, cfg->screen_height,
								 cfg->inverted_y);

	input_report_abs(dev, reported_x_code, reported_x, false, K_FOREVER);
	input_report_abs(dev, reported_y_code, reported_y, false, K_FOREVER);
}

static uint16_t tsc2007_scale_axis(uint16_t raw, int raw_min, uint16_t raw_max, uint32_t size)
{
	if (size == 0U || raw_max <= raw_min) {
		return raw;
	}

	if (raw <= raw_min) {
		return 0U;
	}

	if (raw >= raw_max) {
		return (uint16_t)(size - 1U);
	}

	return (uint16_t)(((uint32_t)(raw - raw_min) * (size - 1U)) /
			  (uint32_t)(raw_max - raw_min));
}

static void tsc2007_report_release(const struct device *dev, struct tsc2007_data *data)
{
	if (!data->pressed) {
		return;
	}

	input_report_key(dev, INPUT_BTN_TOUCH, 0, true, K_FOREVER);
	data->pressed = false;
}

static int tsc2007_read_sample(const struct tsc2007_config *config, uint8_t func, uint8_t power,
			       uint16_t *value)
{
	return tsc2007_read_sample_at(&config->bus, config->bus.addr, func, power, value);
}

static bool tsc2007_irq_is_configured(const struct tsc2007_config *config)
{
	return config->int_gpio.port != NULL;
}

static int tsc2007_irq_configure(const struct tsc2007_config *config, gpio_flags_t flags)
{
	if (!tsc2007_irq_is_configured(config)) {
		return 0;
	}

	return gpio_pin_interrupt_configure_dt(&config->int_gpio, flags);
}

static int tsc2007_process(const struct device *dev)
{
	const struct tsc2007_config *config = dev->config;
	struct tsc2007_data *data = dev->data;
	uint16_t dummy;
	uint16_t z1;
	uint16_t z2;
	uint16_t raw_x1;
	uint16_t raw_y1;
	uint16_t raw_x2;
	uint16_t raw_y2;
	uint16_t x;
	uint16_t y;
	int ret;

	/* Keep the read order from the known-good project: sample panel axes
	 * before pressure, then confirm stability with a second axis read pair.
	 * On this board the alternate order tends to produce long reject-pressure
	 * streaks before a touch is considered valid.
	 */
	ret = tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_Y, TSC2007_ADON_IRQOFF, &raw_y1);
	if (ret < 0) {
		return ret;
	}

	ret = tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_X, TSC2007_ADON_IRQOFF, &raw_x1);
	if (ret < 0) {
		return ret;
	}

	ret = tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_Z1, TSC2007_ADON_IRQOFF, &z1);
	if (ret < 0) {
		return ret;
	}

	ret = tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_Z2, TSC2007_ADON_IRQOFF, &z2);
	if (ret < 0) {
		return ret;
	}

	ret = tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_Y, TSC2007_ADON_IRQOFF, &raw_y2);
	if (ret < 0) {
		return ret;
	}

	ret = tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_X, TSC2007_ADON_IRQOFF, &raw_x2);
	if (ret < 0) {
		return ret;
	}

	(void)tsc2007_read_sample_at(&config->bus, data->active_addr,
				     TSC2007_FUNC_TEMP0, TSC2007_POWERDOWN_IRQON, &dummy);

	if (z1 < config->pressure_min || z2 <= z1) {
		if (z1 != 0U || z2 != 0U) {
			tsc2007_diag_log(data, "reject-pressure", z1, z2,
					 raw_x1, raw_y1, raw_x2, raw_y2);
		}
		tsc2007_report_release(dev, data);
		return 0;
	}

	if (tsc2007_abs_diff(raw_x1, raw_x2) > TSC2007_STABILITY_DELTA ||
	    tsc2007_abs_diff(raw_y1, raw_y2) > TSC2007_STABILITY_DELTA ||
	    tsc2007_raw_value_invalid(raw_x1) || tsc2007_raw_value_invalid(raw_y1) ||
	    tsc2007_raw_value_invalid(raw_x2) || tsc2007_raw_value_invalid(raw_y2)) {
		tsc2007_diag_log(data, "reject-unstable", z1, z2,
				 raw_x1, raw_y1, raw_x2, raw_y2);
		tsc2007_report_release(dev, data);
		return 0;
	}

	x = tsc2007_scale_axis(raw_x1, config->raw_x_min, config->raw_x_max,
			       config->common.screen_width);
	y = tsc2007_scale_axis(raw_y1, config->raw_y_min, config->raw_y_max,
			       config->common.screen_height);

	if (!data->pressed) {
		tsc2007_diag_log(data, "press", z1, z2,
				 raw_x1, raw_y1, raw_x2, raw_y2);
	}

	tsc2007_report_pos(dev, x, y);
	input_report_key(dev, INPUT_BTN_TOUCH, 1, true, K_FOREVER);
	data->pressed = true;

	return 0;
}

static void tsc2007_poll_work_handler(struct k_work *work)
{
	struct k_work_delayable *dwork = CONTAINER_OF(work, struct k_work_delayable, work);
	struct tsc2007_data *data = CONTAINER_OF(dwork, struct tsc2007_data, poll_work);
	const struct device *dev = data->dev;
	const struct tsc2007_config *config = dev->config;
	int ret;

	ret = tsc2007_process(dev);
	if (ret < 0) {
		if (ret != data->last_error) {
			LOG_ERR("TSC2007 read failed: %d", ret);
			data->last_error = ret;
		}
		tsc2007_report_release(dev, data);
	} else {
		data->last_error = 0;
	}

	if (tsc2007_irq_is_configured(config)) {
		if (data->pressed) {
			k_work_reschedule(&data->poll_work, K_MSEC(config->poll_interval_ms));
		} else {
			ret = tsc2007_irq_configure(config, GPIO_INT_EDGE_TO_ACTIVE);
			if (ret < 0) {
				LOG_ERR("Failed to re-enable TSC2007 IRQ: %d", ret);
				k_work_reschedule(&data->poll_work, K_MSEC(config->poll_interval_ms));
				return;
			}

			/* If PENIRQ is already active again, we missed the edge while IRQ
			 * was masked. Switch back to work processing immediately.
			 */
			if (gpio_pin_get_dt(&config->int_gpio) > 0) {
				(void)tsc2007_irq_configure(config, GPIO_INT_DISABLE);
				k_work_reschedule(&data->poll_work, K_NO_WAIT);
			}
		}
	} else {
		k_work_reschedule(&data->poll_work, K_MSEC(config->poll_interval_ms));
	}
}

static void tsc2007_interrupt_handler(const struct device *port,
				      struct gpio_callback *cb,
				      uint32_t pins)
{
	struct tsc2007_data *data = CONTAINER_OF(cb, struct tsc2007_data, int_gpio_cb);
	const struct tsc2007_config *config = data->dev->config;

	ARG_UNUSED(port);
	ARG_UNUSED(pins);

	(void)tsc2007_irq_configure(config, GPIO_INT_DISABLE);
	k_work_reschedule(&data->poll_work, K_NO_WAIT);
}

static int tsc2007_init(const struct device *dev)
{
	const struct tsc2007_config *config = dev->config;
	struct tsc2007_data *data = dev->data;
	uint16_t tmp;
	int ret;

	if (!i2c_is_ready_dt(&config->bus)) {
		LOG_ERR("I2C bus %s not ready", config->bus.bus->name);
		return -ENODEV;
	}

	data->dev = dev;
	data->pressed = false;
	data->last_error = 0;
	data->last_diag_log_ms = 0;
	data->active_addr = config->bus.addr;

	if (!tsc2007_select_active_address(config, data)) {
		ret = tsc2007_read_sample(config, TSC2007_FUNC_TEMP0,
					  TSC2007_POWERDOWN_IRQON, &tmp);
		if (ret < 0) {
			LOG_ERR("TSC2007 setup failed: %d", ret);
			tsc2007_scan_bus(config);
			return ret;
		}
		data->active_addr = config->bus.addr;
	}

	k_work_init_delayable(&data->poll_work, tsc2007_poll_work_handler);

	if (tsc2007_irq_is_configured(config)) {
		if (!gpio_is_ready_dt(&config->int_gpio)) {
			LOG_ERR("TSC2007 IRQ GPIO controller not ready");
			return -ENODEV;
		}

		ret = gpio_pin_configure_dt(&config->int_gpio, GPIO_INPUT);
		if (ret < 0) {
			LOG_ERR("Failed to configure TSC2007 IRQ pin: %d", ret);
			return ret;
		}

		gpio_init_callback(&data->int_gpio_cb, tsc2007_interrupt_handler,
				   BIT(config->int_gpio.pin));
		ret = gpio_add_callback_dt(&config->int_gpio, &data->int_gpio_cb);
		if (ret < 0) {
			LOG_ERR("Failed to add TSC2007 IRQ callback: %d", ret);
			return ret;
		}

		ret = tsc2007_irq_configure(config, GPIO_INT_EDGE_TO_ACTIVE);
		if (ret < 0) {
			LOG_ERR("Failed to enable TSC2007 IRQ: %d", ret);
			return ret;
		}

		/* Handle the case where the panel is already touched at boot. */
		if (gpio_pin_get_dt(&config->int_gpio) > 0) {
			(void)tsc2007_irq_configure(config, GPIO_INT_DISABLE);
			k_work_schedule(&data->poll_work, K_NO_WAIT);
		} else {
			k_work_schedule(&data->poll_work, K_NO_WAIT);
		}

		LOG_INF("TSC2007 touchscreen ready on %s (irq, addr=0x%02x)",
			config->bus.bus->name, data->active_addr);
	} else {
		k_work_schedule(&data->poll_work, K_NO_WAIT);
		LOG_INF("TSC2007 touchscreen ready on %s (polling, addr=0x%02x)",
			config->bus.bus->name, data->active_addr);
	}

	return 0;
}

#define TSC2007_DEFINE(inst)                                                                  \
	static const struct tsc2007_config tsc2007_config_##inst = {                         \
		.common = INPUT_TOUCH_DT_INST_COMMON_CONFIG_INIT(inst),                        \
		.bus = I2C_DT_SPEC_INST_GET(inst),                                            \
		.int_gpio = GPIO_DT_SPEC_INST_GET_OR(inst, int_gpios, {0}),                   \
		.raw_x_min = DT_INST_PROP(inst, raw_x_min),                                   \
		.raw_y_min = DT_INST_PROP(inst, raw_y_min),                                   \
		.raw_x_max = DT_INST_PROP(inst, raw_x_max),                                   \
		.raw_y_max = DT_INST_PROP(inst, raw_y_max),                                   \
		.pressure_min = DT_INST_PROP(inst, pressure_min),                             \
		.poll_interval_ms = DT_INST_PROP(inst, poll_interval_ms),                     \
	};                                                                                   \
	static struct tsc2007_data tsc2007_data_##inst;                                       \
	DEVICE_DT_INST_DEFINE(inst, tsc2007_init, NULL, &tsc2007_data_##inst,                 \
			      &tsc2007_config_##inst, POST_KERNEL,                            \
			      CONFIG_INPUT_INIT_PRIORITY, NULL);

DT_INST_FOREACH_STATUS_OKAY(TSC2007_DEFINE)
