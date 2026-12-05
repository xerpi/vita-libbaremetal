#include "sysroot.h"
#include "utils.h"

#define SYSROOT_HW_INFO_MODEL_MASK   0xFF0000
#define SYSROOT_HW_INFO_MODEL_VITA2K 0x800000

#define SYSROOT_DOLCE_DEVICE_TYPE   0x101
#define SYSROOT_DOLCE_DEVICE_CONFIG 0x408
#define SYSROOT_DEVICE_CONFIG_DOLCE BIT(9)

#define SYSROOT_DIAG_DEVICE_TYPE   0x103
#define SYSROOT_DIAG_DEVICE_CONFIG 0x010
#define SYSROOT_DIAG_TYPE	   0x024

#define SYSROOT_HW_FLAGS0_AU_CODEC_MASK	    0x3
#define SYSROOT_HW_FLAGS0_AU_CODEC_CONEXANT 0x1

static const struct sysroot_buffer *sysroot;

void sysroot_init(const struct sysroot_buffer *sysroot_buffer)
{
	sysroot = sysroot_buffer;
}

uint32_t sysroot_get_hw_info(void)
{
	return sysroot->hw_info;
}

static bool sysroot_hw_info_is_dolce(void)
{
	const uint32_t hw_info_mask =
		sysroot->hw_info & SYSROOT_HW_INFO_MODEL_MASK;

	return hw_info_mask == 0x700000 || hw_info_mask == 0x720000 ||
	       hw_info_mask == 0x510000;
}

bool sysroot_model_is_vita(void)
{
	const uint16_t device_type = bswap16(sysroot->device_type);

	if ((device_type - 0x100 > 0x11) || sysroot_model_is_dolce()) {
		if (!sysroot_model_is_diag())
			return false;

		if (sysroot_hw_info_is_dolce())
			return false;
	}

	return true;
}

bool sysroot_model_is_dolce(void)
{
	const uint16_t device_config = bswap16(sysroot->device_config);
	const uint16_t device_type = bswap16(sysroot->device_type);

	if (device_type == SYSROOT_DOLCE_DEVICE_TYPE &&
	    device_config == SYSROOT_DOLCE_DEVICE_CONFIG)
		return true;

	if (device_config & SYSROOT_DEVICE_CONFIG_DOLCE)
		return true;

	return sysroot_model_is_diag() && sysroot_hw_info_is_dolce();
}

bool sysroot_model_is_vita2k(void)
{
	const uint32_t hw_info_mask =
		sysroot->hw_info & SYSROOT_HW_INFO_MODEL_MASK;

	if (sysroot_model_is_dolce())
		return false;

	if (hw_info_mask == SYSROOT_HW_INFO_MODEL_VITA2K)
		return true;

	return false;
}

bool sysroot_model_is_diag(void)
{
	const uint16_t device_config = bswap16(sysroot->device_config);
	const uint16_t device_type = bswap16(sysroot->device_type);
	const uint16_t type = bswap16(sysroot->type);

	if (device_type != SYSROOT_DIAG_DEVICE_TYPE ||
	    device_config != SYSROOT_DIAG_DEVICE_CONFIG)
		return false;

	if (type == SYSROOT_DIAG_TYPE)
		return true;

	return false;
}

bool sysroot_is_au_codec_ic_conexant(void)
{
	return (sysroot->hw_flags[0] & SYSROOT_HW_FLAGS0_AU_CODEC_MASK) ==
	       SYSROOT_HW_FLAGS0_AU_CODEC_CONEXANT;
}
