#ifndef MIPI_DCS_H
#define MIPI_DCS_H

/* MIPI Display Command Set commands, named as in Linux include/video/mipi_display.h */
#define MIPI_DCS_ENTER_SLEEP_MODE 0x10
#define MIPI_DCS_EXIT_SLEEP_MODE  0x11
#define MIPI_DCS_SET_GAMMA_CURVE  0x26
#define MIPI_DCS_SET_DISPLAY_OFF  0x28
#define MIPI_DCS_SET_DISPLAY_ON	  0x29
#define MIPI_DCS_READ_DDB_START	  0xA1

#endif
