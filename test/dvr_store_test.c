/* dvr.c storage guards on the host: old-clip rotation and clip naming. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#define DVR_LOCAL "."
#define DVR_CMD "record.cmd"
#include "../view/dvr.c"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); fails++; } } while (0)

static void touch_ns(const char *dir, const char *name, time_t mtime, long nsec, size_t size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    if (size) {
        char b[1024];
        memset(b, 'x', sizeof b);
        while (size) {
            const size_t n = size < sizeof b ? size : sizeof b;
            if (write(fd, b, n) != (ssize_t)n) break;
            size -= n;
        }
    }
    close(fd);
    struct timespec ts[2] = { { mtime, nsec }, { mtime, nsec } };
    utimensat(AT_FDCWD, path, ts, 0);
}

static void touch(const char *dir, const char *name, time_t mtime, size_t size)
{
    touch_ns(dir, name, mtime, 0, size);
}

int main(void)
{
    char dir[] = "/tmp/tg-dvr-store-XXXXXX";
    CHECK(mkdtemp(dir) != NULL, "temp dir");
    char p[512];
    snprintf(p, sizeof p, "%s/Notes.mp4", dir); touch(dir, "Notes.mp4", 1, 10);
    snprintf(p, sizeof p, "%s/Analog_0001.mp4", dir); touch(dir, "Analog_0001.mp4", 100, 100);
    snprintf(p, sizeof p, "%s/Analog_0002.mp4", dir); touch(dir, "Analog_0002.mp4", 300, 300);
    snprintf(p, sizeof p, "%s/Analog_0003.mp4", dir); touch(dir, "Analog_0003.mp4", 200, 200);
    snprintf(p, sizeof p, "%s/Analog_0004.mp4.tmp", dir); touch(dir, "Analog_0004.mp4.tmp", 2, 10);
    snprintf(p, sizeof p, "%s/hw_live.h264", dir); touch(dir, "hw_live.h264", 0, 50);

    snprintf(p, sizeof p, "%s/Analog_0002.mp4", dir);
    CHECK(file_size(p) == 300, "file_size reads the spool size");
    CHECK(same_fs(dir, dir) == 1, "the same directory is the same filesystem");
    CHECK(fs_free_bytes(dir) > 0 && fs_free_bytes("/nonexistent-dir-tg") == ULLONG_MAX, "free space, unknown path");

    /* Target already met: nothing is touched. */
    const unsigned long long have = fs_free_bytes(dir);
    CHECK(make_room(dir, have) == 1, "space already enough");
    snprintf(p, sizeof p, "%s/Analog_0001.mp4", dir);
    CHECK(access(p, F_OK) == 0, "no clip deleted when there is room");

    /* Unreachable target: every finished Analog clip goes, ending in .mp4 only, others stay. */
    CHECK(make_room(dir, ULLONG_MAX - 1) == 0, "unreachable target reported");
    const char *gone[] = { "Analog_0001.mp4", "Analog_0002.mp4", "Analog_0003.mp4" };
    for (unsigned i = 0; i < sizeof gone / sizeof *gone; i++) {
        snprintf(p, sizeof p, "%s/%s", dir, gone[i]);
        CHECK(access(p, F_OK) != 0, "finished Analog clip removed");
    }
    const char *stay[] = { "Notes.mp4", "Analog_0004.mp4.tmp", "hw_live.h264" };
    for (unsigned i = 0; i < sizeof stay / sizeof *stay; i++) {
        snprintf(p, sizeof p, "%s/%s", dir, stay[i]);
        CHECK(access(p, F_OK) == 0, "unrelated file kept");
        unlink(p);
    }

    /* Oldest by nanosecond mtime wins even when its filename sorts later. */
    touch_ns(dir, "Analog_0001.mp4", 500, 900, 16);
    touch_ns(dir, "Analog_0002.mp4", 500, 100, 2 * 1024 * 1024);
    const unsigned long long before = fs_free_bytes(dir);
    CHECK(make_room(dir, before + 1) == 1, "freeing the old 2 MiB clip meets the target");
    snprintf(p, sizeof p, "%s/Analog_0002.mp4", dir);
    CHECK(access(p, F_OK) != 0, "older nanosecond clip removed");
    snprintf(p, sizeof p, "%s/Analog_0001.mp4", dir);
    CHECK(access(p, F_OK) == 0, "newer nanosecond clip kept");
    unlink(p);

    /* open_clip takes the next free number and never clobbers an existing clip. */
    snprintf(g_dir, sizeof g_dir, "%s", dir);
    touch(dir, "Analog_0001.mp4", 50, 1);
    char out[300] = "";
    const int fd = open_clip(out, sizeof out);
    CHECK(fd >= 0, "open_clip creates a clip");
    if (fd >= 0) close(fd);
    snprintf(p, sizeof p, "%s/Analog_0002.mp4", dir);
    CHECK(!strcmp(out, p), "open_clip skips the used number");
    unlink(out);
    snprintf(p, sizeof p, "%s/Analog_0001.mp4", dir);
    unlink(p);
    /* live view startup cleanup: stale spool, FIFO, record command go; user files stay */
    {
        char cwd[512];
        CHECK(getcwd(cwd, sizeof cwd) != NULL, "getcwd");
        touch(dir, "hw_live.h264", 1, 10);
        touch(dir, "hw_fifo.nv12", 1, 10);
        touch(dir, "record.cmd", 1, 10);
        touch(dir, "keep.txt", 1, 10);
        CHECK(chdir(dir) == 0, "chdir");
        dvr_cleanup();
        CHECK(chdir(cwd) == 0, "chdir back");
        const char *gone[] = { "hw_live.h264", "hw_fifo.nv12", "record.cmd" };
        for (unsigned i = 0; i < 3; i++) {
            snprintf(p, sizeof p, "%s/%s", dir, gone[i]);
            CHECK(access(p, F_OK) != 0, "stale DVR file removed");
        }
        snprintf(p, sizeof p, "%s/keep.txt", dir);
        CHECK(access(p, F_OK) == 0, "unrelated file kept");
        unlink(p);
        snprintf(p, sizeof p, "%s/files.lock", dir);
        unlink(p);
    }
    rmdir(dir);
    printf(fails ? "FAILED\n" : "dvr store tests passed\n");
    return fails != 0;
}
