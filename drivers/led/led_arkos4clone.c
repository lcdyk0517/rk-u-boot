/*
 * Power LEDs of the "arkos4clone-led" node (RK3326 handhelds).
 *
 * The kernel drives this node with leds-arkos4clone.c; U-Boot only needs the
 * two charge indicators, so they are exposed through the LED uclass with the
 * labels charge_animation looks for:
 *   led-gpio            one GPIO, two colours: "battery_charging" is the colour
 *                       of the high level (led-high-color, red on these
 *                       boards), "battery_full" the one of the low level
 *                       (led-low-color, blue).
 *   led-red, led-blue   "battery_charging" and "battery_full".
 * That is also what the kernel does: red while charging, blue when full.
 *
 * SPDX-License-Identifier: GPL-2.0+
 */

#include <common.h>
#include <dm.h>
#include <errno.h>
#include <led.h>
#include <asm/gpio.h>
#include <dm/lists.h>

#define LED_CHARGING_LABEL	"battery_charging"
#define LED_FULL_LABEL		"battery_full"

struct arkos4clone_leds {
	struct gpio_desc bicolor;
	struct gpio_desc red;
	struct gpio_desc blue;
};

struct led_arkos4clone_priv {
	struct gpio_desc *gpio;
	int on_level;		/* level that lights this colour up */
};

/* One GPIO can't be requested twice, so the node's device holds them all */
static int arkos4clone_leds_probe(struct udevice *dev)
{
	struct arkos4clone_leds *leds = dev_get_priv(dev);
	int ret;

	if (dev_read_prop(dev, "led-gpio", NULL)) {
		ret = gpio_request_by_name(dev, "led-gpio", 0, &leds->bicolor,
					   GPIOD_IS_OUT);
		if (ret)
			dev_err(dev, "cannot request led-gpio: %d\n", ret);
		return 0;
	}

	if (dev_read_prop(dev, "led-red", NULL)) {
		ret = gpio_request_by_name(dev, "led-red", 0, &leds->red,
					   GPIOD_IS_OUT);
		if (ret)
			dev_err(dev, "cannot request led-red: %d\n", ret);
	}
	if (dev_read_prop(dev, "led-blue", NULL)) {
		ret = gpio_request_by_name(dev, "led-blue", 0, &leds->blue,
					   GPIOD_IS_OUT);
		if (ret)
			dev_err(dev, "cannot request led-blue: %d\n", ret);
	}

	return 0;
}

static int bind_led(struct udevice *dev, ofnode node, const char *label)
{
	struct led_uc_plat *uc_plat;
	struct udevice *child;
	int ret;

	ret = device_bind_driver_to_node(dev, "led_arkos4clone", label, node,
					 &child);
	if (ret)
		return ret;
	uc_plat = dev_get_uclass_platdata(child);
	uc_plat->label = label;

	return 0;
}

static int arkos4clone_leds_bind(struct udevice *dev)
{
	ofnode node = dev_ofnode(dev);
	bool bicolor = dev_read_prop(dev, "led-gpio", NULL);
	int ret = 0;

	if (bicolor || dev_read_prop(dev, "led-red", NULL)) {
		ret = bind_led(dev, node, LED_CHARGING_LABEL);
		if (ret)
			return ret;
	}
	if (bicolor || dev_read_prop(dev, "led-blue", NULL))
		ret = bind_led(dev, node, LED_FULL_LABEL);

	return ret;
}

static struct gpio_desc *led_gpio(struct udevice *dev, int *on_level)
{
	struct arkos4clone_leds *leds = dev_get_priv(dev->parent);
	const char *label = ((struct led_uc_plat *)dev_get_uclass_platdata(dev))->label;
	struct gpio_desc *gpio;

	/*
	 * The two colours of a single GPIO: the charging colour is the high
	 * level, the full colour the low one.
	 */
	if (dm_gpio_is_valid(&leds->bicolor)) {
		gpio = &leds->bicolor;
		*on_level = strcmp(label, LED_CHARGING_LABEL) ? 0 : 1;
	} else if (!strcmp(label, LED_CHARGING_LABEL)) {
		gpio = &leds->red;
		*on_level = 1;
	} else {
		gpio = &leds->blue;
		*on_level = 1;
	}

	return gpio;
}

static int led_arkos4clone_set_state(struct udevice *dev, enum led_state_t state)
{
	struct led_arkos4clone_priv *priv = dev_get_priv(dev);
	int ret;

	switch (state) {
	case LEDST_OFF:
	case LEDST_ON:
		break;
	case LEDST_TOGGLE:
		ret = dm_gpio_get_value(priv->gpio);
		if (ret < 0)
			return ret;
		state = ret == priv->on_level ? LEDST_OFF : LEDST_ON;
		break;
	default:
		return -ENOSYS;
	}

	return dm_gpio_set_value(priv->gpio, state == LEDST_ON ?
				 priv->on_level : !priv->on_level);
}

static enum led_state_t led_arkos4clone_get_state(struct udevice *dev)
{
	struct led_arkos4clone_priv *priv = dev_get_priv(dev);
	int ret;

	ret = dm_gpio_get_value(priv->gpio);
	if (ret < 0)
		return ret;

	return ret == priv->on_level ? LEDST_ON : LEDST_OFF;
}

static int led_arkos4clone_probe(struct udevice *dev)
{
	struct led_arkos4clone_priv *priv = dev_get_priv(dev);
	struct gpio_desc *gpio;
	int on_level;

	gpio = led_gpio(dev, &on_level);
	if (!dm_gpio_is_valid(gpio))
		return -ENODEV;

	priv->gpio = gpio;
	priv->on_level = on_level;

	return 0;
}

static const struct led_ops led_arkos4clone_ops = {
	.set_state	= led_arkos4clone_set_state,
	.get_state	= led_arkos4clone_get_state,
};

static const struct udevice_id arkos4clone_leds_ids[] = {
	{ .compatible = "arkos4clone-led" },
	{ }
};

U_BOOT_DRIVER(arkos4clone_leds) = {
	.name		= "arkos4clone_leds",
	.id		= UCLASS_LED,
	.of_match	= arkos4clone_leds_ids,
	.bind		= arkos4clone_leds_bind,
	.probe		= arkos4clone_leds_probe,
	.priv_auto_alloc_size = sizeof(struct arkos4clone_leds),
};

/* Bound by arkos4clone_leds_bind() to the same node, one per colour */
U_BOOT_DRIVER(led_arkos4clone) = {
	.name		= "led_arkos4clone",
	.id		= UCLASS_LED,
	.probe		= led_arkos4clone_probe,
	.ops		= &led_arkos4clone_ops,
	.priv_auto_alloc_size = sizeof(struct led_arkos4clone_priv),
};
