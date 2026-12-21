/* SPDX-License-Identifier: MIT */
#include <inttypes.h>
#include <baremetal/syscon.h>
#include "sample_log.h"
#include "usb_host.h"

static const char *const usb_host_port_states[] = {
	[EHCI_PORT_OFF] = "port off",
	[EHCI_PORT_EMPTY] = "no device",
	[EHCI_PORT_DEBOUNCE] = "device settling",
	[EHCI_PORT_RESETTING] = "resetting the port",
	[EHCI_PORT_RECOVERY] = "reset done",
	[EHCI_PORT_ENABLED] = "high speed device enabled",
	[EHCI_PORT_COMPANION] = "full or low speed, on the OHCI",
	[EHCI_PORT_ERROR] = "port reset failed",
};

void usb_host_init(struct usb_host *host)
{
	syscon_dolce_usb_set_power(true);
	host->ret = ehci_init(&host->ehci, EHCI_BUS_2);
	if (host->ret < 0) {
		LOG("USB host: init failed: %d\n", host->ret);
		return;
	}
	host->on = true;

	ehci_get_info(&host->ehci, &host->info);
	LOG("USB host: EHCI %x.%02x, %u port, %u companion, OHCI revision "
	    "0x%02" PRIX32 ", HCSPARAMS 0x%08" PRIX32 " HCCPARAMS 0x%08" PRIX32
	    "\n",
	    host->info.version >> 8, host->info.version & 0xFF,
	    host->info.ports, host->info.companions, host->info.ohci_revision,
	    host->info.hcsparams, host->info.hccparams);

	ehci_port_set_power(&host->ehci, 0, true);
}

void usb_host_draw_label(const struct screen *screen)
{
	screen_label(screen, LINE_USB_HOST, "USB Host");
}

void usb_host_poll(struct screen *screen, struct usb_host *host)
{
	const uint32_t version = host->info.version;
	const uint32_t ohci = host->info.ohci_revision;
	enum ehci_port_state old, state;

	if (!host->on) {
		screen_text(screen, LINE_USB_HOST, "init failed: %d",
			    host->ret);
		return;
	}

	old = host->ehci.port[0].state;
	state = ehci_port_poll(&host->ehci, 0);
	if (state != old) {
		LOG("USB host: %s, PORTSC 0x%08" PRIX32 "\n",
		    usb_host_port_states[state],
		    ehci_port_status(&host->ehci, 0));
	}
	screen_text(screen, LINE_USB_HOST,
		    "EHCI %" PRIx32 ".%02" PRIx32 " OHCI %" PRIu32 ".%" PRIu32
		    ", %s",
		    version >> 8, version & 0xFF, ohci >> 4, ohci & 0xF,
		    usb_host_port_states[state]);
}

void usb_host_fini(struct usb_host *host)
{
	if (host->on)
		ehci_fini(&host->ehci);
	host->on = false;
	syscon_dolce_usb_set_power(false);
}
