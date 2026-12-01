#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

static void check(int passed, const char *name)
{
    if (passed) return;
    perror(name);
    exit(EXIT_FAILURE);
}

int main(void)
{
    int render = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
    check(render >= 0, "open SimpleDRM render node");
    int card = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    check(card >= 0, "open SimpleDRM card");
    struct drm_get_cap cap = {.capability = DRM_CAP_PRIME};
    check(ioctl(render, DRM_IOCTL_GET_CAP, &cap) == 0, "read PRIME capabilities");
    check((cap.value & (DRM_PRIME_CAP_IMPORT | DRM_PRIME_CAP_EXPORT)) ==
          (DRM_PRIME_CAP_IMPORT | DRM_PRIME_CAP_EXPORT), "check PRIME capabilities");
    struct drm_mode_create_dumb dumb = {.width = 800, .height = 1280, .bpp = 32};
    check(ioctl(render, DRM_IOCTL_MODE_CREATE_DUMB, &dumb) == 0, "allocate render-node buffer");
    struct drm_mode_map_dumb map = {.handle = dumb.handle};
    check(ioctl(render, DRM_IOCTL_MODE_MAP_DUMB, &map) == 0, "render buffer map ioctl");
    uint32_t *mapping = mmap(NULL, dumb.size, PROT_READ | PROT_WRITE, MAP_SHARED, render, map.offset);
    check(mapping != MAP_FAILED, "map render buffer");
    mapping[0] = UINT32_C(0x0012ab34);
    struct drm_prime_handle prime = {.handle = dumb.handle, .flags = DRM_CLOEXEC | DRM_RDWR};
    check(ioctl(render, DRM_IOCTL_PRIME_HANDLE_TO_FD, &prime) == 0, "export render PRIME fd");
    uint32_t *shared = mmap(NULL, dumb.size, PROT_READ, MAP_SHARED, prime.fd, 0);
    check(shared != MAP_FAILED && shared[0] == mapping[0], "read shared PRIME pixels");
    check(ioctl(card, DRM_IOCTL_PRIME_FD_TO_HANDLE, &prime) == 0, "import PRIME into scanout card");
    struct drm_mode_fb_cmd2 fb = {
        .width = 800, .height = 1280, .pixel_format = DRM_FORMAT_XRGB8888,
        .handles = {prime.handle}, .pitches = {dumb.pitch},
    };
    check(ioctl(card, DRM_IOCTL_MODE_ADDFB2, &fb) == 0, "create framebuffer from shared GEM");
    check(ioctl(card, DRM_IOCTL_MODE_RMFB, &fb.fb_id) == 0, "remove test framebuffer");
    printf("Shared 800x1280 XRGB8888 buffer, pitch %u, first pixel %08x\n",
           dumb.pitch, shared[0]);
    close(prime.fd);
    close(card);
    close(render);
    return EXIT_SUCCESS;
}
