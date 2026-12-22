/* SPDX-License-Identifier: MIT */
#include "usb_storage.h"
#include "libc.h"
#include "timer.h"
#include "utils.h"

#define USB_CLASS_STORAGE	   0x08
#define USB_STORAGE_SUBCLASS_SCSI  0x06
#define USB_STORAGE_PROTOCOL_BULK  0x50
/* Bulk-Only Transport 1.0 section 3.1 */
#define USB_STORAGE_REQ_BULK_RESET 0xFF

/* The command and status wrappers, sections 5.1 and 5.2 */
#define USB_STORAGE_CBW_SIGNATURE 0x43425355
#define USB_STORAGE_CSW_SIGNATURE 0x53425355
#define USB_STORAGE_CBW_TAG	  4
#define USB_STORAGE_CBW_LENGTH	  8
#define USB_STORAGE_CBW_FLAGS	  12
#define USB_STORAGE_CBW_CDB_SIZE  14
#define USB_STORAGE_CBW_CDB	  15
#define USB_STORAGE_CSW_TAG	  4
#define USB_STORAGE_CSW_RESIDUE	  8
#define USB_STORAGE_CSW_STATUS	  12
#define USB_STORAGE_STATUS_PASSED 0
#define USB_STORAGE_STATUS_FAILED 1

#define SCSI_TEST_UNIT_READY   0x00
#define SCSI_REQUEST_SENSE     0x03
#define SCSI_INQUIRY	       0x12
#define SCSI_READ_CAPACITY_10  0x25
#define SCSI_READ_10	       0x28
#define SCSI_WRITE_10	       0x2A
#define SCSI_SYNCHRONIZE_CACHE 0x35

#define SCSI_CDB_6	       6
#define SCSI_CDB_10	       10
#define SCSI_INQUIRY_SIZE      36
#define SCSI_INQUIRY_REMOVABLE BIT(7)
#define SCSI_INQUIRY_VENDOR    8
#define SCSI_INQUIRY_PRODUCT   16
#define SCSI_SENSE_SIZE	       18
#define SCSI_CAPACITY_SIZE     8
#define SCSI_TYPE_DISK	       0
#define SCSI_TYPE_MASK	       0x1F
#define SCSI_SENSE_KEY_MASK    0xF
#define SCSI_SENSE_ILLEGAL     0x5
#define SCSI_SENSE_NO_MEDIUM   0x3A /* The code, with key 2 */

/* 120 KiB with 512 byte sectors, some sticks do not take more at once */
#define USB_STORAGE_MAX_SECTORS	     240
#define USB_STORAGE_TIMEOUT_US	     5000000
#define USB_STORAGE_READY_TIMEOUT_US 5000000
#define USB_STORAGE_READY_POLL_MS    100

/*
 * Make a device that lost track wait for a command again, section 5.3.4. Does
 * the three steps in any case and returns the first error.
 */
static int usb_storage_reset(struct usb_storage *storage)
{
	struct usb_device *dev = storage->dev;
	const int reset = usb_device_request(
		dev, USB_TYPE_CLASS | USB_RECIP_INTERFACE,
		USB_STORAGE_REQ_BULK_RESET, 0, storage->interface, nullptr, 0);
	const int in =
		usb_device_clear_halt(dev, &storage->in, storage->in_endpoint);
	const int out = usb_device_clear_halt(dev, &storage->out,
					      storage->out_endpoint);

	if (reset < 0)
		return reset;
	return in < 0 ? in : out;
}

/* The data stage: a device ends it with a stall when it has no more to say */
static int usb_storage_data(struct usb_storage *storage, bool in, void *data,
			    uint32_t size)
{
	struct usb_pipe *pipe = in ? &storage->in : &storage->out;
	const int ret =
		usb_pipe_transfer(pipe, data, size, USB_STORAGE_TIMEOUT_US);

	if (ret != USB_ERROR_STALL)
		return ret;
	return usb_device_clear_halt(storage->dev, pipe,
				     in ? storage->in_endpoint
					: storage->out_endpoint);
}

static int usb_storage_read_status(struct usb_storage *storage)
{
	int ret =
		usb_pipe_transfer(&storage->in, storage->csw,
				  USB_STORAGE_CSW_SIZE, USB_STORAGE_TIMEOUT_US);

	/* One stall is allowed here, section 6.7.2 */
	if (ret == USB_ERROR_STALL) {
		ret = usb_device_clear_halt(storage->dev, &storage->in,
					    storage->in_endpoint);
		if (ret < 0)
			return ret;
		ret = usb_pipe_transfer(&storage->in, storage->csw,
					USB_STORAGE_CSW_SIZE,
					USB_STORAGE_TIMEOUT_US);
	}
	if (ret < 0)
		return ret;
	if (ret != USB_STORAGE_CSW_SIZE ||
	    le_u32_load(storage->csw) != USB_STORAGE_CSW_SIGNATURE ||
	    le_u32_load(&storage->csw[USB_STORAGE_CSW_TAG]) != storage->tag ||
	    storage->csw[USB_STORAGE_CSW_STATUS] > USB_STORAGE_STATUS_FAILED) {
		return USB_STORAGE_ERROR_PROTOCOL;
	}

	return 0;
}

/*
 * Run one command. Returns the bytes of data that count,
 * USB_STORAGE_ERROR_FAILED when the device refused it, or another error, after
 * which the device was reset. When that fails too, its error is returned.
 */
static int usb_storage_command(struct usb_storage *storage, const uint8_t *cdb,
			       uint8_t cdb_size, bool in, void *data,
			       uint32_t size)
{
	uint8_t *cbw = storage->cbw;
	uint32_t residue;
	int ret;

	memset(cbw, 0, USB_STORAGE_CBW_SIZE);
	le_u32_store(cbw, USB_STORAGE_CBW_SIGNATURE);
	le_u32_store(&cbw[USB_STORAGE_CBW_TAG], ++storage->tag);
	le_u32_store(&cbw[USB_STORAGE_CBW_LENGTH], size);
	cbw[USB_STORAGE_CBW_FLAGS] = in ? USB_DIR_IN : 0;
	cbw[USB_STORAGE_CBW_CDB_SIZE] = cdb_size;
	memcpy(&cbw[USB_STORAGE_CBW_CDB], cdb, cdb_size);

	ret = usb_pipe_transfer(&storage->out, cbw, USB_STORAGE_CBW_SIZE,
				USB_STORAGE_TIMEOUT_US);
	if (ret >= 0 && size > 0)
		ret = usb_storage_data(storage, in, data, size);
	if (ret >= 0)
		ret = usb_storage_read_status(storage);
	if (ret < 0) {
		const int reset = usb_storage_reset(storage);

		return reset < 0 ? reset : ret;
	}

	if (storage->csw[USB_STORAGE_CSW_STATUS] != USB_STORAGE_STATUS_PASSED)
		return USB_STORAGE_ERROR_FAILED;
	residue = le_u32_load(&storage->csw[USB_STORAGE_CSW_RESIDUE]);

	return residue <= size ? size - residue : 0;
}

/* Ask why the last command failed, which also clears the condition */
static int usb_storage_request_sense(struct usb_storage *storage)
{
	const uint8_t cdb[SCSI_CDB_6] = {
		SCSI_REQUEST_SENSE, 0, 0, 0, SCSI_SENSE_SIZE,
	};
	uint8_t *sense = storage->reply;
	const int ret = usb_storage_command(storage, cdb, sizeof(cdb), true,
					    sense, SCSI_SENSE_SIZE);

	if (ret < 0)
		return ret;
	storage->sense.key = sense[2] & SCSI_SENSE_KEY_MASK;
	storage->sense.code = sense[12];
	storage->sense.qualifier = sense[13];

	return 0;
}

/* A command that has to move all of its data, with the sense on a failure */
static int usb_storage_run(struct usb_storage *storage, const uint8_t *cdb,
			   uint8_t cdb_size, bool in, void *data, uint32_t size)
{
	const int ret =
		usb_storage_command(storage, cdb, cdb_size, in, data, size);

	if (ret == USB_STORAGE_ERROR_FAILED) {
		const int sense_ret = usb_storage_request_sense(storage);

		return sense_ret < 0 ? sense_ret : ret;
	}
	if (ret >= 0 && (uint32_t)ret < size)
		return USB_STORAGE_ERROR_PROTOCOL;

	return ret < 0 ? ret : 0;
}

/* Copy a text field of the INQUIRY data without the spaces at its end */
static void usb_storage_copy_text(char *text, const uint8_t *field, size_t size)
{
	while (size > 0 && (field[size - 1] == ' ' || field[size - 1] == '\0'))
		size--;
	for (size_t i = 0; i < size; i++)
		text[i] = field[i] >= ' ' && field[i] <= '~' ? field[i] : '?';
	text[size] = '\0';
}

static int usb_storage_inquiry(struct usb_storage *storage)
{
	const uint8_t cdb[SCSI_CDB_6] = {
		SCSI_INQUIRY, 0, 0, 0, SCSI_INQUIRY_SIZE,
	};
	uint8_t *data = storage->reply;
	const int ret = usb_storage_run(storage, cdb, sizeof(cdb), true, data,
					SCSI_INQUIRY_SIZE);

	if (ret < 0)
		return ret;
	if ((data[0] & SCSI_TYPE_MASK) != SCSI_TYPE_DISK)
		return USB_STORAGE_ERROR_NONE;
	storage->removable = data[1] & SCSI_INQUIRY_REMOVABLE;
	usb_storage_copy_text(storage->vendor, &data[SCSI_INQUIRY_VENDOR],
			      sizeof(storage->vendor) - 1);
	usb_storage_copy_text(storage->product, &data[SCSI_INQUIRY_PRODUCT],
			      sizeof(storage->product) - 1);

	return 0;
}

/* The first commands fail until the device has told about its power on */
static int usb_storage_wait_ready(struct usb_storage *storage)
{
	const uint8_t cdb[SCSI_CDB_6] = { SCSI_TEST_UNIT_READY };
	const uint32_t start = timer_get_us();

	do {
		const int ret = usb_storage_run(storage, cdb, sizeof(cdb),
						false, nullptr, 0);

		if (ret != USB_STORAGE_ERROR_FAILED)
			return ret;
		if (storage->sense.code == SCSI_SENSE_NO_MEDIUM)
			break;
		mdelay(USB_STORAGE_READY_POLL_MS);
	} while (timer_get_us() - start < USB_STORAGE_READY_TIMEOUT_US);

	return USB_STORAGE_ERROR_NOT_READY;
}

static int usb_storage_read_capacity(struct usb_storage *storage)
{
	const uint8_t cdb[SCSI_CDB_10] = { SCSI_READ_CAPACITY_10 };
	uint8_t *data = storage->reply;
	uint32_t last;
	const int ret = usb_storage_run(storage, cdb, sizeof(cdb), true, data,
					SCSI_CAPACITY_SIZE);

	if (ret < 0)
		return ret;
	last = be_u32_load(data);
	if (last == UINT32_MAX)
		return USB_STORAGE_ERROR_CAPACITY;
	storage->sectors = last + 1;
	storage->sector_size = be_u32_load(&data[4]);

	return storage->sector_size > 0 ? 0 : USB_STORAGE_ERROR_PROTOCOL;
}

/* Find the storage interface, configure the device and open its endpoints */
static int usb_storage_open(struct usb_storage *storage)
{
	struct usb_device *dev = storage->dev;
	const uint8_t *config = dev->buf;
	const struct usb_config_descriptor *head = (const void *)config;
	const struct usb_interface_descriptor *interface;
	const struct usb_endpoint_descriptor *in, *out;
	int ret;

	ret = usb_device_get_config(dev, 0, dev->buf, sizeof(dev->buf));
	if (ret < 0)
		return ret;
	if (ret < USB_DT_CONFIG_SIZE)
		return USB_STORAGE_ERROR_NONE;
	interface = usb_config_find_interface(config, ret, USB_CLASS_STORAGE,
					      USB_STORAGE_SUBCLASS_SCSI,
					      USB_STORAGE_PROTOCOL_BULK);
	if (!interface)
		return USB_STORAGE_ERROR_NONE;
	in = usb_config_find_endpoint(config, ret, interface,
				      USB_ENDPOINT_XFER_BULK, true);
	out = usb_config_find_endpoint(config, ret, interface,
				       USB_ENDPOINT_XFER_BULK, false);
	if (!in || !out)
		return USB_STORAGE_ERROR_NONE;

	storage->interface = interface->interface_number;
	storage->in_endpoint = in->endpoint_address;
	storage->out_endpoint = out->endpoint_address;

	ret = usb_device_set_config(dev, head->configuration_value);
	if (ret < 0)
		return ret;
	ret = usb_device_open(dev, &storage->in, in);
	if (ret < 0)
		return ret;
	ret = usb_device_open(dev, &storage->out, out);
	if (ret < 0)
		usb_pipe_close(&storage->in);

	return ret;
}

int usb_storage_init(struct usb_storage *storage, struct usb_device *dev)
{
	int ret;

	memset(storage, 0, sizeof(*storage));
	storage->dev = dev;

	ret = usb_storage_open(storage);
	if (ret < 0)
		return ret;

	ret = usb_storage_inquiry(storage);
	if (ret == 0)
		ret = usb_storage_wait_ready(storage);
	if (ret == 0)
		ret = usb_storage_read_capacity(storage);
	if (ret < 0)
		usb_storage_fini(storage);

	return ret;
}

void usb_storage_fini(struct usb_storage *storage)
{
	usb_pipe_close(&storage->in);
	usb_pipe_close(&storage->out);
}

static int usb_storage_transfer(struct usb_storage *storage, bool in,
				uint32_t sector, uint32_t count, uint8_t *buf)
{
	if (sector > storage->sectors || count > storage->sectors - sector)
		return USB_ERROR_ARGUMENT;

	while (count > 0) {
		const uint32_t n = min(count, USB_STORAGE_MAX_SECTORS);
		uint8_t cdb[SCSI_CDB_10] = { in ? SCSI_READ_10
						: SCSI_WRITE_10 };
		int ret;

		be_u32_store(&cdb[2], sector);
		cdb[7] = n >> 8;
		cdb[8] = n;
		ret = usb_storage_run(storage, cdb, sizeof(cdb), in, buf,
				      n * storage->sector_size);
		if (ret < 0)
			return ret;
		sector += n;
		count -= n;
		buf += n * storage->sector_size;
	}

	return 0;
}

int usb_storage_read(struct usb_storage *storage, uint32_t sector,
		     uint32_t count, void *buf)
{
	return usb_storage_transfer(storage, true, sector, count, buf);
}

int usb_storage_write(struct usb_storage *storage, uint32_t sector,
		      uint32_t count, const void *buf)
{
	/* The OUT endpoint only reads from it */
	return usb_storage_transfer(storage, false, sector, count,
				    (uint8_t *)buf);
}

int usb_storage_flush(struct usb_storage *storage)
{
	const uint8_t cdb[SCSI_CDB_10] = { SCSI_SYNCHRONIZE_CACHE };
	const int ret =
		usb_storage_run(storage, cdb, sizeof(cdb), false, nullptr, 0);

	/* A device without a cache may not know the command */
	if (ret == USB_STORAGE_ERROR_FAILED &&
	    storage->sense.key == SCSI_SENSE_ILLEGAL) {
		return 0;
	}

	return ret;
}
