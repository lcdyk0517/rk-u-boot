/*
 * GPIO LEDs behind the vendor "led-3562" node (RK3562 handhelds).
 *
 * The kernel side uses its own led-3562 driver; U-Boot only needs the two
 * charging indicators, so every child is exposed through the LED uclass:
 *   label "red"          -> "battery_charging"
 *   label "blue"/"green" -> "battery_full"
 * charge_animation falls back to these labels when the DT has no
 * rockchip,charging-led / rockchip,charged-led phandles, which lets the
 * kernel DTB stay the single board DTB.
 *
 * SPDX-License-Identifier: GPL-2.0+
 */

#include <common.h>
#include <dm.h>
#include <errno.h>
#include <led.h>
#include <asm/gpio.h>
#include <dm/lists.h>

DECLARE_GLOBAL_DATA_PTR;

struct led_3562_priv {
	struct gpio_desc gpio;
};

static int led_3562_set_state(struct udevice *dev, enum led_state_t state)
{
	struct led_3562_priv *priv = dev_get_priv(dev);
	int ret;

	if (!dm_gpio_is_valid(&priv->gpio))
		return -EREMOTEIO;

	switch (state) {
	case LEDST_OFF:
	case LEDST_ON:
		break;
	case LEDST_TOGGLE:
		ret = dm_gpio_get_value(&priv->gpio);
		if (ret < 0)
			return ret;
		state = !ret;
		break;
	default:
		return -ENOSYS;
	}

	return dm_gpio_set_value(&priv->gpio, state);
}

static enum led_state_t led_3562_get_state(struct udevice *dev)
{
	struct led_3562_priv *priv = dev_get_priv(dev);
	int ret;

	if (!dm_gpio_is_valid(&priv->gpio))
		return -EREMOTEIO;

	ret = dm_gpio_get_value(&priv->gpio);
	if (ret < 0)
		return ret;

	return ret ? LEDST_ON : LEDST_OFF;
}

static int led_3562_probe(struct udevice *dev)
{
	struct led_uc_plat *uc_plat = dev_get_uclass_platdata(dev);
	struct led_3562_priv *priv = dev_get_priv(dev);
	const char *state;
	int ret;

	/* Ignore the top-level LED node */
	if (!uc_plat->label)
		return 0;

	ret = gpio_request_by_name(dev, "gpios", 0, &priv->gpio, GPIOD_IS_OUT);
	if (ret) {
		printf("Failed to request gpios of led '%s'\n", uc_plat->label);
		return ret;
	}

	state = dev_read_prop(dev, "default-state", NULL);
	if (state) {
		if (!strcmp(state, "on"))
			ret = led_3562_set_state(dev, LEDST_ON);
		else if (!strcmp(state, "off"))
			ret = led_3562_set_state(dev, LEDST_OFF);
	}

	return ret;
}

static int led_3562_remove(struct udevice *dev)
{
	struct led_3562_priv *priv = dev_get_priv(dev);

	if (dm_gpio_is_valid(&priv->gpio))
		dm_gpio_free(dev, &priv->gpio);

	return 0;
}

static const char *led_3562_uclass_label(const char *label)
{
	if (!strcmp(label, "red"))
		return "battery_charging";

	return "battery_full";
}

static int led_3562_bind(struct udevice *parent)
{
	struct udevice *dev;
	ofnode node;
	int ret;

	dev_for_each_subnode(node, parent) {
		struct led_uc_plat *uc_plat;
		const char *label;

		label = ofnode_read_string(node, "label");
		if (!label) {
			debug("%s: node %s has no label\n", __func__,
			      ofnode_get_name(node));
			return -EINVAL;
		}
		ret = device_bind_driver_to_node(parent, "led_3562",
						 ofnode_get_name(node),
						 node, &dev);
		if (ret)
			return ret;
		uc_plat = dev_get_uclass_platdata(dev);
		uc_plat->label = led_3562_uclass_label(label);
	}

	return 0;
}

static const struct led_ops led_3562_ops = {
	.set_state	= led_3562_set_state,
	.get_state	= led_3562_get_state,
};

static const struct udevice_id led_3562_ids[] = {
	{ .compatible = "led-3562" },
	{ }
};

U_BOOT_DRIVER(led_3562) = {
	.name		= "led_3562",
	.id		= UCLASS_LED,
	.of_match	= led_3562_ids,
	.bind		= led_3562_bind,
	.probe		= led_3562_probe,
	.remove		= led_3562_remove,
	.ops		= &led_3562_ops,
	.priv_auto_alloc_size = sizeof(struct led_3562_priv),
};
