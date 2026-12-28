#include "athrill_device_if.h"
#include <string.h>

static const char *host_value(const AthrillDeviceCreateArgs *args, const char *key)
{
	const char *value;

	if (args->target_ops->host_value(args->target, key, &value) != 0) {
		return "";
	}
	return value;
}

static sint32 create(const AthrillDeviceCreateArgs *args, void **instance)
{
	const char *index = host_value(args, ATHRILL_DEVICE_MACHINE_INDEX_HOST_VALUE);
	const char *independent = host_value(args, ATHRILL_DEVICE_INDEPENDENT_HOST_VALUE);

	if (strcmp(index, host_value(args, "HAKO_AIRCRAFT_INDEX")) != 0 ||
		strcmp(independent, host_value(args, "TEST_INDEPENDENT")) != 0 ||
		strcmp(host_value(args, ATHRILL_DEVICE_STOP_REQUESTED_HOST_VALUE), "0") != 0 ||
		strcmp(host_value(args, "DEVICE_CONFIG_RASPIMOUSE_MANIFEST"), "mouse.json") != 0) {
		return -1;
	}
	*instance = args->target;
	return 0;
}

static void destroy(void *instance)
{
	(void)instance;
}

static const AthrillDeviceModelOps model = {
	.abi_major = ATHRILL_DEVICE_ABI_MAJOR,
	.abi_minor = ATHRILL_DEVICE_ABI_MINOR,
	.struct_size = sizeof(model),
	.model_name = "host-values",
	.model_version = "1",
	.create = create,
	.destroy = destroy,
};

static const char *const compatibles[] = { "test,arm" };
static const AthrillDeviceModelRegistration models[] = {
	{ compatibles, 1U, &model },
};

__attribute__((visibility("default")))
const uint32 athrill_device_plugin_multi_instance_v1 = 1U;

__attribute__((visibility("default")))
const AthrillDevicePlugin athrill_device_plugin_v1 = {
	ATHRILL_DEVICE_PLUGIN_MAGIC, ATHRILL_DEVICE_ABI_MAJOR, ATHRILL_DEVICE_ABI_MINOR,
	sizeof(AthrillDevicePlugin), "host-values", "1", models, 1U
};
