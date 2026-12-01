#include <drm/drm.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s DRM-card\n", argv[0]);
        return 2;
    }
    int card = open(argv[1], O_RDWR | O_CLOEXEC);
    if (card < 0) {
        perror("open DRM card");
        return 1;
    }

    uint32_t last_sequence = 0;
    int64_t last_timestamp = 0;
    for (int i = 0; i < 20; ++i) {
        union drm_wait_vblank vblank = {
            .request = { .type = _DRM_VBLANK_RELATIVE, .sequence = 1 },
        };
        if (ioctl(card, DRM_IOCTL_WAIT_VBLANK, &vblank) < 0) {
            fprintf(stderr, "%s: wait vblank failed: %s\n", argv[1], strerror(errno));
            close(card);
            return 1;
        }
        int64_t time_us = (int64_t)vblank.reply.tval_sec * 1000000 + vblank.reply.tval_usec;
        printf("%s sequence=%u time_us=%" PRId64, argv[1], vblank.reply.sequence, time_us);
        if (i > 0)
            printf(" step=%u interval_us=%" PRId64, vblank.reply.sequence - last_sequence,
                   time_us - last_timestamp);
        putchar('\n');
        last_sequence = vblank.reply.sequence;
        last_timestamp = time_us;
    }
    close(card);
    return 0;
}
