/* SPDX-License-Identifier: MIT */
#include "sysroot.h"
#include "kbl.h"
#include "syscon.h"
#include "utils.h"

/* Development kit sub code of the PlayStation TV */
#define SYSROOT_TOOL_DOLCE_PRODUCT_SUB_CODE 0x408
#define SYSROOT_PRODUCT_SUB_CODE_DOLCE	    BIT(9)

/* Japanese retail units with these codes are diag units */
#define SYSROOT_DIAG_PRODUCT_SUB_CODE 0x010
#define SYSROOT_DIAG_FACTORY_CODE     0x024

#define SYSROOT_HARDWARE_FLAGS0_AU_CODEC_MASK	  0x3
#define SYSROOT_HARDWARE_FLAGS0_AU_CODEC_CONEXANT 0x1
/* Either bit set: the main screen is an LCD, not an OLED */
#define SYSROOT_HARDWARE_FLAGS0_PANEL_LCD	  0x9

/* Which multi connector wiring a board has, from the hardware info */
static const struct {
	uint32_t mask;
	uint32_t value;
	enum sysroot_multi_connector kind;
} sysroot_multi_connectors[] = {
	{ 0xDF0000, 0x400000, SYSROOT_MULTI_CONNECTOR_KIND1 },
	{ 0xFF0000, 0x300000, SYSROOT_MULTI_CONNECTOR_KIND1 },
	/* The Vita 2000 boards, see syscon_hardware_info_is_vita2k() */
	{ 0xFD0000, 0x800000, SYSROOT_MULTI_CONNECTOR_KIND2 },
	{ 0xFF0000, 0x900000, SYSROOT_MULTI_CONNECTOR_KIND2 },
};

static const struct kbl_param *kbl;

static bool sysroot_hardware_info_is_dolce(void)
{
	const uint32_t model =
		kbl->hardware_info & SYSCON_HARDWARE_INFO_MODEL_MASK;

	return model == 0x700000 || model == 0x720000 || model == 0x510000;
}

void sysroot_init(const struct kbl_param *kbl_param)
{
	kbl = kbl_param;
}

uint32_t sysroot_get_hardware_info(void)
{
	return kbl->hardware_info;
}

bool sysroot_model_is_vita(void)
{
	const uint16_t product_code = bswap16(kbl->pscode.product_code);

	if (product_code < KBL_PRODUCT_CODE_TEST ||
	    product_code > KBL_PRODUCT_CODE_CEX_RSV3 ||
	    sysroot_model_is_dolce()) {
		if (!sysroot_model_is_diag())
			return false;

		if (sysroot_hardware_info_is_dolce())
			return false;
	}

	return true;
}

bool sysroot_model_is_dolce(void)
{
	const uint16_t product_sub_code = bswap16(kbl->pscode.product_sub_code);
	const uint16_t product_code = bswap16(kbl->pscode.product_code);

	if (product_code == KBL_PRODUCT_CODE_TOOL &&
	    product_sub_code == SYSROOT_TOOL_DOLCE_PRODUCT_SUB_CODE) {
		return true;
	}

	if (product_sub_code & SYSROOT_PRODUCT_SUB_CODE_DOLCE)
		return true;

	return sysroot_model_is_diag() && sysroot_hardware_info_is_dolce();
}

bool sysroot_model_is_vita2k(void)
{
	return !sysroot_model_is_dolce() &&
	       syscon_hardware_info_is_vita2k(kbl->hardware_info);
}

bool sysroot_model_is_vita2k_or_later(void)
{
	return (kbl->hardware_info & SYSCON_HARDWARE_INFO_MODEL_MASK) >=
	       SYSCON_HARDWARE_INFO_MODEL_VITA2K;
}

bool sysroot_model_is_diag(void)
{
	const uint16_t product_sub_code = bswap16(kbl->pscode.product_sub_code);
	const uint16_t product_code = bswap16(kbl->pscode.product_code);
	const uint16_t factory_code = bswap16(kbl->pscode.factory_code);

	return product_code == KBL_PRODUCT_CODE_CEX_J1 &&
	       product_sub_code == SYSROOT_DIAG_PRODUCT_SUB_CODE &&
	       factory_code == SYSROOT_DIAG_FACTORY_CODE;
}

bool sysroot_is_au_codec_ic_conexant(void)
{
	return (kbl->hardware_flags[0] &
		SYSROOT_HARDWARE_FLAGS0_AU_CODEC_MASK) ==
	       SYSROOT_HARDWARE_FLAGS0_AU_CODEC_CONEXANT;
}

bool sysroot_panel_is_lcd(void)
{
	return kbl->hardware_flags[0] & SYSROOT_HARDWARE_FLAGS0_PANEL_LCD;
}

enum sysroot_multi_connector sysroot_get_multi_connector(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(sysroot_multi_connectors); i++) {
		if ((kbl->hardware_info & sysroot_multi_connectors[i].mask) ==
		    sysroot_multi_connectors[i].value) {
			return sysroot_multi_connectors[i].kind;
		}
	}

	return SYSROOT_MULTI_CONNECTOR_NONE;
}
