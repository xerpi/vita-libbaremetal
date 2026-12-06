#include "sysroot.h"
#include "utils.h"

#define SYSROOT_HARDWARE_INFO_MODEL_MASK   0xFF0000
#define SYSROOT_HARDWARE_INFO_MODEL_VITA2K 0x800000

#define SYSROOT_DOLCE_PRODUCT_CODE     0x101
#define SYSROOT_DOLCE_PRODUCT_SUB_CODE 0x408
#define SYSROOT_PRODUCT_SUB_CODE_DOLCE BIT(9)

#define SYSROOT_DIAG_PRODUCT_CODE     0x103
#define SYSROOT_DIAG_PRODUCT_SUB_CODE 0x010
#define SYSROOT_DIAG_FACTORY_CODE     0x024

#define SYSROOT_HARDWARE_FLAGS0_AU_CODEC_MASK	  0x3
#define SYSROOT_HARDWARE_FLAGS0_AU_CODEC_CONEXANT 0x1

static const struct kbl_param *kbl;

void sysroot_init(const struct kbl_param *kbl_param)
{
	kbl = kbl_param;
}

uint32_t sysroot_get_hw_info(void)
{
	return kbl->hardware_info;
}

static bool sysroot_hw_info_is_dolce(void)
{
	const uint32_t hw_info_mask =
		kbl->hardware_info & SYSROOT_HARDWARE_INFO_MODEL_MASK;

	return hw_info_mask == 0x700000 || hw_info_mask == 0x720000 ||
	       hw_info_mask == 0x510000;
}

bool sysroot_model_is_vita(void)
{
	const uint16_t product_code = bswap16(kbl->pscode.product_code);

	if ((product_code - 0x100 > 0x11) || sysroot_model_is_dolce()) {
		if (!sysroot_model_is_diag())
			return false;

		if (sysroot_hw_info_is_dolce())
			return false;
	}

	return true;
}

bool sysroot_model_is_dolce(void)
{
	const uint16_t product_sub_code = bswap16(kbl->pscode.product_sub_code);
	const uint16_t product_code = bswap16(kbl->pscode.product_code);

	if (product_code == SYSROOT_DOLCE_PRODUCT_CODE &&
	    product_sub_code == SYSROOT_DOLCE_PRODUCT_SUB_CODE)
		return true;

	if (product_sub_code & SYSROOT_PRODUCT_SUB_CODE_DOLCE)
		return true;

	return sysroot_model_is_diag() && sysroot_hw_info_is_dolce();
}

bool sysroot_model_is_vita2k(void)
{
	const uint32_t hw_info_mask =
		kbl->hardware_info & SYSROOT_HARDWARE_INFO_MODEL_MASK;

	return !sysroot_model_is_dolce() &&
	       hw_info_mask == SYSROOT_HARDWARE_INFO_MODEL_VITA2K;
}

bool sysroot_model_is_diag(void)
{
	const uint16_t product_sub_code = bswap16(kbl->pscode.product_sub_code);
	const uint16_t product_code = bswap16(kbl->pscode.product_code);
	const uint16_t factory_code = bswap16(kbl->pscode.factory_code);

	return product_code == SYSROOT_DIAG_PRODUCT_CODE &&
	       product_sub_code == SYSROOT_DIAG_PRODUCT_SUB_CODE &&
	       factory_code == SYSROOT_DIAG_FACTORY_CODE;
}

bool sysroot_is_au_codec_ic_conexant(void)
{
	return (kbl->hardware_flags[0] &
		SYSROOT_HARDWARE_FLAGS0_AU_CODEC_MASK) ==
	       SYSROOT_HARDWARE_FLAGS0_AU_CODEC_CONEXANT;
}
