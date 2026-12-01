// SPDX-License-Identifier: GPL-2.0-only
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/panfrost_drm.h>

int main(void)
{
	for (int node = 128; node < 144; node++) {
		char path[32];
		char name[32] = {0};
		struct drm_version version = { .name_len = sizeof(name) - 1, .name = name };
		struct drm_panfrost_get_param product = { .param = DRM_PANFROST_PARAM_GPU_PROD_ID };
		struct drm_panfrost_get_param cores = { .param = DRM_PANFROST_PARAM_SHADER_PRESENT };

		snprintf(path, sizeof(path), "/dev/dri/renderD%d", node);
		int fd = open(path, O_RDWR | O_CLOEXEC);
		if (fd < 0)
			continue;
		if (ioctl(fd, DRM_IOCTL_VERSION, &version) || strcmp(name, "panfrost")) {
			close(fd);
			continue;
		}
		if (ioctl(fd, DRM_IOCTL_PANFROST_GET_PARAM, &product) ||
		    ioctl(fd, DRM_IOCTL_PANFROST_GET_PARAM, &cores)) {
			perror("Panfrost get_param");
			close(fd);
			return 1;
		}
		printf("%s: %s %d.%d, GPU product 0x%" PRIx64 ", shader mask 0x%" PRIx64 "\n",
		       path, name, version.version_major, version.version_minor,
		       (uint64_t)product.value, (uint64_t)cores.value);
		close(fd);
		return !product.value || !cores.value;
	}
	fputs("Panfrost render device unavailable\n", stderr);
	return 1;
}
