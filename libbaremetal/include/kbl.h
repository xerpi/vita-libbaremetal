/* SPDX-License-Identifier: MIT */
#ifndef KBL_H
#define KBL_H

#include <stddef.h>
#include <stdint.h>

/*
 * Parameters the kernel boot loader hands over, laid out and named as
 * SceKblParam in vitasdk
 */
struct kbl_pa_range {
	uint32_t addr;
	uint32_t size;
};

struct kbl_dipsw {
	uint32_t cp_timestamp_1;
	uint16_t cp_version;
	uint16_t cp_build_id;
	uint32_t cp_timestamp_2;
	uint32_t aslr_seed;
	uint32_t sdk_flags;
	uint32_t shell_flags;
	uint32_t debug_control_flags;
	uint32_t system_control_flags;
};
static_assert(sizeof(struct kbl_dipsw) == 0x20);

/* The codes are stored big endian */
struct kbl_pscode {
	uint16_t company_code;
	uint16_t product_code;
	uint16_t product_sub_code;
	uint16_t factory_code;
};
static_assert(sizeof(struct kbl_pscode) == 8);

/* Product codes in struct kbl_pscode, as listed by vitasdk */
#define KBL_PRODUCT_CODE_TEST	  0x100 /* internal test unit */
#define KBL_PRODUCT_CODE_TOOL	  0x101 /* development kit */
#define KBL_PRODUCT_CODE_DEX	  0x102 /* testing kit */
#define KBL_PRODUCT_CODE_CEX_J1	  0x103 /* retail, Japan */
#define KBL_PRODUCT_CODE_CEX_UC2  0x104 /* retail, United States */
#define KBL_PRODUCT_CODE_CEX_CEL  0x105
#define KBL_PRODUCT_CODE_CEX_KR2  0x106
#define KBL_PRODUCT_CODE_CEX_CEK  0x107
#define KBL_PRODUCT_CODE_CEX_MX2  0x108
#define KBL_PRODUCT_CODE_CEX_AU3  0x109
#define KBL_PRODUCT_CODE_CEX_E12  0x10A
#define KBL_PRODUCT_CODE_CEX_TW1  0x10B /* retail, Taiwan */
#define KBL_PRODUCT_CODE_CEX_RU3  0x10C
#define KBL_PRODUCT_CODE_CEX_CN9  0x10D
#define KBL_PRODUCT_CODE_CEX_HK5  0x10E
#define KBL_PRODUCT_CODE_CEX_RSV1 0x10F
#define KBL_PRODUCT_CODE_CEX_RSV2 0x110
#define KBL_PRODUCT_CODE_CEX_RSV3 0x111

struct [[gnu::packed]] kbl_param {
	uint16_t version;
	uint16_t size;
	uint32_t current_fw_version;
	uint32_t factory_fw_version;
	uint32_t unk_0c;
	uint32_t unk_10;
	uint8_t unk_14[0xC];
	uint8_t qa_flags[0x10];
	uint8_t boot_flags[0x10];
	struct kbl_dipsw dipsw;
	struct kbl_pa_range dram;
	uint32_t unk_68;
	uint32_t boot_type_indicator_1;
	uint8_t openpsid[0x10];
	struct kbl_pa_range secure_kernel;
	struct kbl_pa_range context_auth_sm;
	struct kbl_pa_range kprx_auth_sm;
	struct kbl_pa_range prog_rvk;
	struct kbl_pscode pscode;
	uint32_t stack_chk_guard;
	uint32_t unk_ac;
	uint8_t session_id[0x10];
	uint32_t unk_c0;
	uint32_t wakeup_factor;
	uint32_t unk_c8;
	uint32_t hold_ctrl;
	uint32_t resume_context_addr;
	uint32_t hardware_info;
	uint32_t boot_type_indicator_2;
	uint32_t unk_dc;
	uint32_t unk_e0;
	uint32_t unk_e4;
	uint8_t hardware_flags[0x10];
	uint32_t bootldr_revision;
	uint32_t magic;
	uint8_t coredump_session_key[0x20];
	uint8_t unused[0xE0];
};
static_assert(sizeof(struct kbl_param) == 0x200);
static_assert(offsetof(struct kbl_param, pscode) == 0xA0);
static_assert(offsetof(struct kbl_param, hardware_info) == 0xD4);
static_assert(offsetof(struct kbl_param, hardware_flags) == 0xE8);

#endif
