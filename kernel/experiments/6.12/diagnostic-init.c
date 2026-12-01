// SPDX-License-Identifier: GPL-2.0-only
// PID 1 for the t402aa diagnostic ramdisk. It only writes to virtual filesystems.
#include <asm/ioctls.h>
#include <asm/termbits.h>
#include <asm/unistd.h>
#include <linux/reboot.h>
#include <linux/utsname.h>
#include <linux/watchdog.h>

#ifdef T402AA_DIAGNOSTIC_DRM
#include <drm/drm.h>
#endif

#define AT_FDCWD (-100)
#define O_WRONLY 1
#define O_RDWR 2
#define O_NONBLOCK 04000

static long syscall5(long number, long first, long second, long third, long fourth, long fifth)
{
	register long x8 __asm__("x8") = number;
	register long x0 __asm__("x0") = first;
	register long x1 __asm__("x1") = second;
	register long x2 __asm__("x2") = third;
	register long x3 __asm__("x3") = fourth;
	register long x4 __asm__("x4") = fifth;

	__asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory");
	return x0;
}

static void pause_seconds(long seconds)
{
	long interval[] = { seconds, 0 };

	syscall5(__NR_nanosleep, (long)interval, 0, 0, 0, 0);
}

static void mount_at(const char *type, const char *destination)
{
	syscall5(__NR_mount, (long)type, (long)destination, (long)type, 0, 0);
}

static void mkdir(const char *path)
{
	syscall5(__NR_mkdirat, AT_FDCWD, (long)path, 0755, 0, 0);
}

static long open_write(const char *path)
{
	return syscall5(__NR_openat, AT_FDCWD, (long)path, O_WRONLY | O_NONBLOCK, 0, 0);
}

static long send_text(long fd, const char *message)
{
	long length = 0;

	while (message[length])
		length++;
	return syscall5(__NR_write, fd, (long)message, length, 0, 0);
}

static long write_text(const char *path, const char *message)
{
	long fd = open_write(path);
	long result;

	if (fd < 0)
		return fd;
	result = send_text(fd, message);
	syscall5(__NR_close, fd, 0, 0, 0, 0);
	return result;
}

static long read_text(const char *path, char *buffer, long capacity)
{
	long fd = syscall5(__NR_openat, AT_FDCWD, (long)path, 0, 0, 0);
	long result;

	if (fd < 0)
		return fd;
	result = syscall5(__NR_read, fd, (long)buffer, capacity, 0, 0);
	syscall5(__NR_close, fd, 0, 0, 0, 0);
	return result;
}

static int pause_ap_watchdog(long watchdog)
{
	const char option[] = "t402aa_stop_watchdog";
	char command_line[2048];
	long length = read_text("/proc/cmdline", command_line, sizeof(command_line));
	long offset;
	unsigned int index;
	int options = WDIOS_DISABLECARD;

	for (offset = 0; offset + (long)sizeof(option) <= length; offset++) {
		if (offset && command_line[offset - 1] != ' ')
			continue;
		for (index = 0; index < sizeof(option) - 1; index++)
			if (command_line[offset + index] != option[index])
				break;
		if (index != sizeof(option) - 1)
			continue;
		if (command_line[offset + index] != ' ' && command_line[offset + index] != '\n')
			continue;
		return syscall5(__NR_ioctl, watchdog, WDIOC_SETOPTIONS, (long)&options, 0, 0) == 0;
	}
	return 0;
}

static void create_usb_tty(void)
{
	char number[32];
	unsigned long major = 0;
	unsigned long minor = 0;
	long i = 0;
	long length = read_text("/sys/class/tty/ttyGS0/dev", number, sizeof(number));
	unsigned long device;

	while (i < length && number[i] >= '0' && number[i] <= '9')
		major = 10 * major + number[i++] - '0';
	if (!major || i >= length || number[i++] != ':')
		return;
	while (i < length && number[i] >= '0' && number[i] <= '9')
		minor = 10 * minor + number[i++] - '0';
	device = (major << 8) | (minor & 255) | ((minor & ~255UL) << 12);
	syscall5(__NR_mknodat, AT_FDCWD, (long)"/dev/ttyGS0", 0020600, device, 0);
}

#define GADGET "/config/usb_gadget/t402aa"
#define CONFIG GADGET "/configs/c.1"
#define FUNCTION "functions/acm.GS0"

static void configure_usb(const char *product)
{
	mkdir(GADGET);
	write_text(GADGET "/idVendor", "0x1d6b");
	write_text(GADGET "/idProduct", "0x0104");
	mkdir(GADGET "/strings/0x409");
	write_text(GADGET "/strings/0x409/manufacturer", "onn kernel diagnostic");
	write_text(GADGET "/strings/0x409/product", product);
	mkdir(CONFIG);
	mkdir(GADGET "/" FUNCTION);
	write_text(GADGET "/" FUNCTION "/console", "1");
	syscall5(__NR_symlinkat, (long)(GADGET "/" FUNCTION), AT_FDCWD,
		 (long)(CONFIG "/acm.GS0"), 0, 0);
}

#ifdef T402AA_DIAGNOSTIC_DRM
static long drm_ioctl(long fd, unsigned long request, void *argument)
{
	return syscall5(__NR_ioctl, fd, request, (long)argument, 0, 0);
}

static long map_drm_buffer(long fd, unsigned long size, unsigned long offset)
{
	register long x8 __asm__("x8") = __NR_mmap;
	register long x0 __asm__("x0") = 0;
	register long x1 __asm__("x1") = size;
	register long x2 __asm__("x2") = 3; /* PROT_READ | PROT_WRITE */
	register long x3 __asm__("x3") = 1; /* MAP_SHARED */
	register long x4 __asm__("x4") = fd;
	register long x5 __asm__("x5") = offset;

	__asm__ volatile("svc #0" : "+r"(x0)
			 : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
			 : "memory");
	return x0;
}

static void report_drm_test(const char *message)
{
	write_text("/dev/kmsg", message);
	write_text("/dev/ttyGS0", message);
}

static const char *show_drm_test_pattern(void)
{
	unsigned int crtc_id = 0, connector_id = 0;
	struct drm_mode_card_res resources = {
		.crtc_id_ptr = (unsigned long)&crtc_id,
		.connector_id_ptr = (unsigned long)&connector_id,
		.count_crtcs = 1,
		.count_connectors = 1,
	};
	struct drm_mode_crtc crtc = {
		.set_connectors_ptr = (unsigned long)&connector_id,
		.count_connectors = 1,
		.mode_valid = 1,
	};
	struct drm_mode_get_connector connector = {
		.modes_ptr = (unsigned long)&crtc.mode,
	};
	struct drm_mode_create_dumb buffer = {
		.width = 800, .height = 1280, .bpp = 32,
	};
	struct drm_mode_map_dumb mapping = {};
	struct drm_mode_fb_cmd fb = {
		.width = 800, .height = 1280, .bpp = 32, .depth = 24,
	};
	long address, card;
	unsigned int x, y;
	unsigned int *row;

	card = syscall5(__NR_openat, AT_FDCWD, (long)"/dev/card0", O_RDWR, 0, 0);
	if (card < 0)
		return "t402aa DRM test could not open card0\n";
	if (drm_ioctl(card, DRM_IOCTL_MODE_GETRESOURCES, &resources) < 0 ||
	    resources.count_crtcs != 1 || resources.count_connectors != 1)
		return "t402aa DRM test expected one CRTC and one connector\n";
	connector.connector_id = connector_id;
	/* The zero-count query discovers modes and connectors' property counts. */
	if (drm_ioctl(card, DRM_IOCTL_MODE_GETCONNECTOR, &connector) < 0 ||
	    connector.count_modes != 1)
		return "t402aa DRM test did not discover one connector mode\n";
	connector.count_modes = 1;
	connector.count_props = 0;
	connector.count_encoders = 0;
	if (drm_ioctl(card, DRM_IOCTL_MODE_GETCONNECTOR, &connector) < 0 ||
	    connector.count_modes != 1 || crtc.mode.hdisplay != 800 || crtc.mode.vdisplay != 1280)
		return "t402aa DRM test could not find the expected 800x1280 mode\n";
	if (drm_ioctl(card, DRM_IOCTL_MODE_CREATE_DUMB, &buffer) < 0 ||
	    buffer.pitch < 800 * 4 || buffer.pitch % 4 || buffer.size / 1280 < buffer.pitch)
		return "t402aa DRM test failed to allocate the scanout buffer\n";
	mapping.handle = buffer.handle;
	if (drm_ioctl(card, DRM_IOCTL_MODE_MAP_DUMB, &mapping) < 0)
		return "t402aa DRM test failed to get the scanout mapping\n";
	address = map_drm_buffer(card, buffer.size, mapping.offset);
	if (address < 0)
		return "t402aa DRM test could not map the scanout buffer\n";

	for (y = 0; y < 1280; y++) {
		row = (unsigned int *)(address + y * (unsigned long)buffer.pitch);
		for (x = 0; x < 800; x++)
			row[x] = ((x / 100) ^ (y / 160)) & 1 ? 0xfff4ebd2 : 0xff314981;
	}

	fb.pitch = buffer.pitch;
	fb.handle = buffer.handle;
	if (drm_ioctl(card, DRM_IOCTL_MODE_ADDFB, &fb) < 0)
		return "t402aa DRM test could not create a framebuffer\n";
	crtc.crtc_id = crtc_id;
	crtc.fb_id = fb.fb_id;
	if (drm_ioctl(card, DRM_IOCTL_MODE_SETCRTC, &crtc) < 0)
		return "t402aa DRM test modeset failed\n";

	report_drm_test("t402aa DRM test committed the checkerboard\n");
	/* The DRM file owns the framebuffer until this diagnostic reboots. */
	for (;;)
		pause_seconds(30);
}

/* Clang can emit this for aggregate initialization in the freestanding init. */
void *memset(void *destination, int byte, unsigned long length)
{
	unsigned char *p = destination;

	while (length--)
		*p++ = byte;
	return destination;
}
#endif

static void start_diagnostic_module(void)
{
#ifdef T402AA_DIAGNOSTIC_DRM
	const char path[] = "/lib/simpledrm.ko";
#else
	const char path[] = "/lib/sspm_v1.ko";
#endif
	long fd = syscall5(__NR_openat, AT_FDCWD, (long)path, 0, 0, 0);
	long child;

	if (fd < 0)
		return;
	// Keep USB responsive if the firmware mailbox waits for a reply.
	child = syscall5(__NR_clone, 17, 0, 0, 0, 0);
	if (child == 0) {
		long result = syscall5(__NR_finit_module, fd, (long)"", 0, 0, 0);

#ifdef T402AA_DIAGNOSTIC_DRM
		if (result == 0)
			report_drm_test(show_drm_test_pattern());
		else
			report_drm_test("t402aa simpledrm module insertion failed\n");
#else
		write_text("/dev/kmsg", result == 0 ? "t402aa SSPM module inserted\n" :
			   "t402aa SSPM module insertion failed\n");
#endif
		syscall5(__NR_exit, result != 0, 0, 0, 0, 0);
	}
	syscall5(__NR_close, fd, 0, 0, 0, 0);
}

static void configure_tty(long tty)
{
	struct termios settings;

	if (syscall5(__NR_ioctl, tty, TCGETS, (long)&settings, 0, 0) == 0) {
		settings.c_lflag &= ~(ECHO | ICANON | ISIG);
		settings.c_cc[VMIN] = 0;
		settings.c_cc[VTIME] = 0;
		syscall5(__NR_ioctl, tty, TCSETS, (long)&settings, 0, 0);
	}
}

static int bootloader_requested(long tty)
{
	const char command[] = "bootloader";
	static unsigned int prefix;
	static int unexpected;
	char input[64];
	long length = syscall5(__NR_read, tty, (long)input, sizeof(input), 0, 0);
	long index;

	for (index = 0; index < length; index++) {
		char byte = input[index];

		if (byte == '\r' || byte == '\n') {
			if (!unexpected && prefix == sizeof(command) - 1)
				return 1;
			prefix = 0;
			unexpected = 0;
		} else if (prefix < sizeof(command) - 1 && byte == command[prefix]) {
			prefix++;
		} else {
			unexpected = 1;
		}
	}
	return 0;
}

static char product[7 + sizeof(((struct new_utsname *)0)->release)] = "t402aa ";

void _start(void)
{
	struct new_utsname version;
	const char prefix[] = "t402aa PID 1: ";
	char message[sizeof(prefix) + sizeof(product) + 1];
	long position = 0;
	unsigned int i;
	int usb_bound = 0;
	long tty = -1;
	long watchdog;
	int watchdog_paused = 0;
	unsigned int intervals;
	char device_info[32];

	mount_at("proc", "/proc");
	mount_at("sysfs", "/sys");
	mount_at("configfs", "/config");
	if (syscall5(__NR_uname, (long)&version, 0, 0, 0, 0) == 0) {
		for (i = 0; i < sizeof(version.release); i++)
			product[7 + i] = version.release[i];
	}
	for (i = 0; prefix[i]; i++)
		message[position++] = prefix[i];
	for (i = 0; product[i]; i++)
		message[position++] = product[i];
	message[position++] = '\n';
	message[position] = '\0';
	write_text("/dev/kmsg", message);
	watchdog = open_write("/dev/watchdog");
	if (watchdog < 0) {
		write_text("/dev/kmsg", "t402aa diagnostic could not open watchdog\n");
		intervals = 8;
	} else {
		write_text("/dev/kmsg", "t402aa diagnostic opened watchdog\n");
		watchdog_paused = pause_ap_watchdog(watchdog);
		if (watchdog_paused)
			write_text("/dev/kmsg", "t402aa stopped AP watchdog for diagnostic\n");
		intervals = 50;
	}

	configure_usb(product);
	create_usb_tty();

	// Retry binding as the MMC/PMIC and USB PHY probes settle.
	for (i = 0; i < intervals; i++) {
		if (i == 6)
			start_diagnostic_module();
		syscall5(__NR_wait4, -1, 0, 1, 0, 0);
		if (watchdog >= 0 && !watchdog_paused)
			send_text(watchdog, "k");
		if (!usb_bound)
			usb_bound = write_text(GADGET "/UDC", "musb-hdrc") > 0 ||
				    write_text(GADGET "/UDC", "musb-hdrc.0.auto") > 0;
		if (usb_bound && tty < 0) {
			tty = syscall5(__NR_openat, AT_FDCWD, (long)"/dev/ttyGS0",
				       O_RDWR | O_NONBLOCK, 0, 0);
			if (tty >= 0)
				configure_tty(tty);
		}
		if (tty >= 0) {
			send_text(tty, message);
			if (watchdog_paused)
				send_text(tty, "t402aa stopped AP watchdog for diagnostic\n");
			else if (watchdog >= 0)
				send_text(tty, "t402aa watchdog opened\n");
			if (read_text("/sys/class/block/mmcblk0/size", device_info, sizeof(device_info)) > 0)
				send_text(tty, "t402aa eMMC mmcblk0 present\n");
			if (read_text("/sys/class/graphics/fb0/name", device_info,
				      sizeof(device_info)) > 0)
				send_text(tty, "t402aa framebuffer fb0 present\n");
			if (bootloader_requested(tty))
				break;
		}
		pause_seconds(2);
	}

	// If the display and USB both remain unavailable, request a return to LK for rollback.
	write_text("/dev/kmsg", "t402aa diagnostic rebooting to bootloader\n");
	syscall5(__NR_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
		 LINUX_REBOOT_CMD_RESTART2, (long)"bootloader", 0);
	for (;;)
		pause_seconds(60);
}
