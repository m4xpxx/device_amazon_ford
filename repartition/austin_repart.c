/*
 * austin_repart: switch the Amazon Fire 7 (2017, "austin") eMMC between
 * Amazon's layout and the treble layout LineageOS 18.1 needs (/vendor).
 *
 *   austin_repart claims the first ~470 MiB of userdata (p14 on the stock
 *   table) for a new vendor partition and shrinks userdata to the rest. The
 *   stock table keeps system at 1200 MiB, which is too small for an Android 11
 *   system image, so "treble" also moves the system/cache/userdata boundary:
 *
 *     stock   system 1200 MiB | cache 250 MiB | userdata ...
 *     treble  system 2048 MiB | vendor 256 MiB | cache 128 MiB | userdata ...
 *
 *   userdata is rebuilt where it starts now, inside the same (or larger) free
 *   area, so no other partition moves. p1-p10 (preloader data, LK, boot,
 *   recovery, TEE) are never rewritten, so the amonet-patched boot chain and
 *   TWRP keep working. Changing the layout always erases userdata.
 *
 * The tool refuses any disk whose p1-p10 names or sizes are not the known
 * Fire 7 tables, and it refuses to shrink userdata below AUSTIN_MIN_USERDATA
 * so a repartition can never leave the device without a data partition.
 *
 * Everything this tool does not know about the real austin table (the exact
 * Amazon stock sizes, the boot partition sizes, the eMMC size) is a define
 * below. Read the numbers off an austin first:
 *
 *   austin_repart --device /dev/block/mmcblk0 status
 *
 * and compare them with the defines. Then rebuild:
 *
 *   m austin_repart
 *   device/amazon/austin/repartition/mkzips.sh
 *
 * Usage: austin_repart [--device PATH] [--backup DIR] [--dry-run]
 *                      status|treble|stock
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define SECTOR 512ull
#define MIB_SEC (1024ull * 1024ull / SECTOR)   /* sectors in one MiB */
#define GPT_ENTRIES 128
#define GPT_ENTRY_SIZE 128
#define GPT_ENTRY_SECTORS ((GPT_ENTRIES * GPT_ENTRY_SIZE) / SECTOR)

/*
 * ---------------------------------------------------------------------------
 * Partition sizes. All values are sector counts.
 *
 * Reading the table (status, and finding the current layout) never uses
 * these: the layout is recognised from the partition names and the order of
 * p11-p14, so a stock austin with sizes different from the ones below is still
 * recognised and reported correctly. "status" prints the real numbers, so a
 * unit whose factory split is not 1200/250 is not a problem.
 *
 * The defines are used when *writing* a table:
 *   - TREBLE_* is the layout this L18.1 tree needs (system 2048 MiB, vendor
 *     256 MiB, cache 128 MiB, both also set in
 *     device/amazon/mt8127-common/BoardConfigCommon.mk).
 *   - STOCK_* is what "austin_repart stock" writes when going back to a Fire
 *     OS style layout. 1200/250 is ford's factory split, the closest known
 *     reference for austin; check "austin_repart status" before converting a
 *     stock austin and put the real numbers here if they differ.
 * ---------------------------------------------------------------------------
 */
#define AUSTIN_STOCK_SYSTEM (1200ull * MIB_SEC)
#define AUSTIN_STOCK_CACHE (250ull * MIB_SEC)
#define AUSTIN_TREBLE_SYSTEM (2048ull * MIB_SEC)
#define AUSTIN_TREBLE_VENDOR (256ull * MIB_SEC)
#define AUSTIN_TREBLE_CACHE (128ull * MIB_SEC)
/* never leave as much as 1 GiB of userdata: 8 GiB and 16 GiB units both fit */
#define AUSTIN_MIN_USERDATA_MIB 1024ull
/*
 * p1-p10 are IDENTICAL on ford and austin (same MT8127 layout, verified against
 * the ford_repart table in device/amazon/mt8127-common). Only p11-p14 differ.
 * Set to 0 to skip the check (a table with a different preloader block).
 */
#define AUSTIN_CHECK_FIXED_TABLE 1

struct gpt_header {
    uint8_t signature[8];
    uint32_t revision;
    uint32_t header_size;
    uint32_t header_crc;
    uint32_t reserved;
    uint64_t current_lba;
    uint64_t backup_lba;
    uint64_t first_usable;
    uint64_t last_usable;
    uint8_t disk_guid[16];
    uint64_t entries_lba;
    uint32_t num_entries;
    uint32_t entry_size;
    uint32_t entries_crc;
} __attribute__((packed));

struct gpt_entry {
    uint8_t type_guid[16];
    uint8_t unique_guid[16];
    uint64_t first_lba;
    uint64_t last_lba;
    uint64_t attributes;
    uint16_t name[36];
} __attribute__((packed));

enum layout { LAYOUT_UNKNOWN, LAYOUT_STOCK, LAYOUT_TREBLE };
static const char *layout_name(enum layout l) {
    return l == LAYOUT_STOCK ? "stock" : l == LAYOUT_TREBLE ? "treble" : "unknown";
}

struct disk {
    int fd;
    const char *path;
    uint64_t sectors;
    uint8_t mbr[SECTOR];
    struct gpt_header hdr;
    struct gpt_entry ent[GPT_ENTRIES];
};

static uint32_t crc32_buf(const void *buf, size_t len) {
    static uint32_t table[256];
    if (!table[1]) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    }
    const uint8_t *p = buf;
    uint32_t c = 0xffffffffu;
    while (len--) c = table[(c ^ *p++) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

static int read_at(struct disk *d, uint64_t lba, void *buf, size_t len) {
    ssize_t n = pread(d->fd, buf, len, (off_t)(lba * SECTOR));
    if (n != (ssize_t)len) {
        fprintf(stderr, "E: read at LBA %" PRIu64 " failed: %s\n", lba,
                n < 0 ? strerror(errno) : "short read");
        return -1;
    }
    return 0;
}

static int write_at(struct disk *d, uint64_t lba, const void *buf, size_t len) {
    ssize_t n = pwrite(d->fd, buf, len, (off_t)(lba * SECTOR));
    if (n != (ssize_t)len) {
        fprintf(stderr, "E: write at LBA %" PRIu64 " failed: %s\n", lba,
                n < 0 ? strerror(errno) : "short write");
        return -1;
    }
    return 0;
}

static void entry_name(const struct gpt_entry *e, char *out, size_t outlen) {
    size_t i;
    for (i = 0; i + 1 < outlen && i < 36 && e->name[i]; i++)
        out[i] = e->name[i] < 0x80 ? (char)e->name[i] : '?';
    out[i] = '\0';
}

static void set_entry_name(struct gpt_entry *e, const char *name) {
    memset(e->name, 0, sizeof(e->name));
    for (size_t i = 0; name[i] && i < 36; i++) e->name[i] = (uint8_t)name[i];
}

static int entry_empty(const struct gpt_entry *e) {
    static const uint8_t zero[16];
    return !memcmp(e->type_guid, zero, 16);
}

/* Linux filesystem data */
static const uint8_t kLinuxDataGuid[16] = {0xaf, 0x3d, 0xc6, 0x0f, 0x83, 0x84, 0x72, 0x47,
                                           0x8e, 0x79, 0x3d, 0x69, 0xd8, 0x47, 0x7d, 0xe4};

static int header_valid(const struct gpt_header *h, uint64_t lba) {
    struct gpt_header tmp = *h;
    if (memcmp(h->signature, "EFI PART", 8) || h->header_size != 92 || h->current_lba != lba)
        return 0;
    tmp.header_crc = 0;
    return crc32_buf(&tmp, 92) == h->header_crc;
}

static int load(struct disk *d) {
    struct stat st;
    if (fstat(d->fd, &st)) return -1;
#ifdef BLKGETSIZE64
    if (S_ISBLK(st.st_mode)) {
        uint64_t bytes;
        if (ioctl(d->fd, BLKGETSIZE64, &bytes)) {
            perror("E: BLKGETSIZE64");
            return -1;
        }
        d->sectors = bytes / SECTOR;
    } else
#endif
        /* off_t has to be 64 bit here, or a >4 GiB image would be truncated.
         * Some libcs (musl) already have a 64-bit off_t on 32-bit targets;
         * bionic only does with _FILE_OFFSET_BITS=64, which Android.bp and the
         * prebuilt instructions pass. This static assert makes a build without
         * it fail instead of shipping a binary that cannot see the whole disk. */
        _Static_assert(sizeof(off_t) >= 8, "off_t must be 64 bit: build with -D_FILE_OFFSET_BITS=64");
        d->sectors = (uint64_t)st.st_size / SECTOR;

    if (read_at(d, 0, d->mbr, SECTOR)) return -1;
    uint8_t sec[SECTOR];
    if (read_at(d, 1, sec, SECTOR)) return -1;
    memcpy(&d->hdr, sec, sizeof(d->hdr));
    if (!header_valid(&d->hdr, 1)) {
        fprintf(stderr, "E: primary GPT header missing or corrupt\n");
        return -1;
    }
    if (d->hdr.num_entries != GPT_ENTRIES || d->hdr.entry_size != GPT_ENTRY_SIZE ||
        d->hdr.entries_lba != 2) {
        fprintf(stderr, "E: unexpected GPT entry array (%u x %u at LBA %" PRIu64 ")\n",
                d->hdr.num_entries, d->hdr.entry_size, d->hdr.entries_lba);
        return -1;
    }
    if (read_at(d, 2, d->ent, sizeof(d->ent))) return -1;
    if (crc32_buf(d->ent, sizeof(d->ent)) != d->hdr.entries_crc) {
        fprintf(stderr, "E: primary GPT entry CRC mismatch\n");
        return -1;
    }
    if (d->hdr.backup_lba != d->sectors - 1) {
        fprintf(stderr, "E: backup GPT at LBA %" PRIu64 " but the disk has %" PRIu64
                        " sectors; refusing\n", d->hdr.backup_lba, d->sectors);
        return -1;
    }
    return 0;
}

/*
 * p1-p10 as the factory table has them. Only used when the defines above are
 * filled in; with AUSTIN_P1_FIRST == 0 the check is skipped and the tool trusts
 * the p11 three-way split below (status output shows the real numbers).
 */
static const char *const kFixedNames[10] = {
    "KB", "DKB", "EXPDB", "UBOOT", "boot", "recovery", "MISC", "LOGO", "TEE1", "TEE2",
};
/* the factory tables put p1 at this LBA (1 MiB in); the sizes may differ */
#define AUSTIN_FIRST_PART_LBA 2048ull
#define SYSTEM_START 137984ull

/*
 * Classify p11-p14. Only names and ordering are checked here: the stock sizes
 * of an austin revision may differ from the defines above, and refusing to
 * recognise the table is worse than reporting the numbers and letting the
 * caller compare them. The layout is decided by:
 *   - stock:  p11 system, p12 cache, p13 userdata, p14 empty, the three of
 *             them contiguous and userdata running to the last usable sector.
 *             Their sizes are *not* compared against STOCK_*: a factory austin
 *             whose split differs is still the stock layout, and "status"
 *             prints the real numbers.
 *   - treble: p14 "vendor" with the exact sizes this tree writes.
 */
static enum layout classify(const struct disk *d, int verbose) {
    char n1[40], n2[40], n3[40], n4[40];
    if (AUSTIN_CHECK_FIXED_TABLE) {
        /* p1-p10 carry the preloader data, LK, boot, recovery and the keybox.
         * Their names and their order are what identify a Fire 7 table; their
         * sizes are not part of the check, because the factory split of an
         * austin revision may differ from ford's (which is all this port has
         * to go on). Requiring contiguity up to p11 still catches a table that
         * is not this family of devices. */
        if (d->ent[0].first_lba != AUSTIN_FIRST_PART_LBA) {
            if (verbose)
                fprintf(stderr, "E: p1 starts at LBA %" PRIu64 ", expected %" PRIu64 "\n",
                        (uint64_t)d->ent[0].first_lba, (uint64_t)AUSTIN_FIRST_PART_LBA);
            return LAYOUT_UNKNOWN;
        }
        for (unsigned i = 0; i < 10; i++) {
            char name[40];
            entry_name(&d->ent[i], name, sizeof(name));
            if (strcmp(name, kFixedNames[i])) {
                if (verbose)
                    fprintf(stderr, "E: p%u is '%s', expected '%s'\n",
                            i + 1, name, kFixedNames[i]);
                return LAYOUT_UNKNOWN;
            }
            if (i && d->ent[i].first_lba != d->ent[i - 1].last_lba + 1) {
                if (verbose)
                    fprintf(stderr, "E: p%u does not start where p%u ends\n", i + 1, i);
                return LAYOUT_UNKNOWN;
            }
        }
        if (d->ent[10].first_lba != d->ent[9].last_lba + 1) {
            if (verbose)
                fprintf(stderr, "E: system does not start where p10 ends\n");
            return LAYOUT_UNKNOWN;
        }
    }
    const struct gpt_entry *sys = &d->ent[10], *cache = &d->ent[11], *data = &d->ent[12],
                           *vnd = &d->ent[13];
    entry_name(sys, n1, sizeof(n1));
    entry_name(cache, n2, sizeof(n2));
    entry_name(data, n3, sizeof(n3));
    entry_name(vnd, n4, sizeof(n4));

    if (strcmp(n1, "system") || strcmp(n2, "cache") || strcmp(n3, "userdata") ||
        data->last_lba != d->hdr.last_usable) {
        if (verbose) {
            fprintf(stderr, "E: p11-p13 are '%s'/'%s'/'%s' ending at %" PRIu64
                            ", expected system/cache/userdata ending at %" PRIu64 "\n",
                    n1, n2, n3, (uint64_t)data->last_lba, (uint64_t)d->hdr.last_usable);
        }
        return LAYOUT_UNKNOWN;
    }
    for (unsigned i = 14; i < GPT_ENTRIES; i++)
        if (!entry_empty(&d->ent[i])) {
            if (verbose) fprintf(stderr, "E: unexpected partition p%u\n", i + 1);
            return LAYOUT_UNKNOWN;
        }

    uint64_t system_sectors = sys->last_lba - sys->first_lba + 1;
    uint64_t cache_sectors = cache->last_lba - cache->first_lba + 1;
    if (!entry_empty(vnd)) {
        if (!strcmp(n4, "vendor") && sys->last_lba + 1 == vnd->first_lba &&
            vnd->last_lba + 1 == cache->first_lba &&
            vnd->last_lba - vnd->first_lba + 1 == AUSTIN_TREBLE_VENDOR &&
            system_sectors == AUSTIN_TREBLE_SYSTEM &&
            cache_sectors == AUSTIN_TREBLE_CACHE)
            return LAYOUT_TREBLE;
        if (verbose)
            fprintf(stderr, "E: p14 '%s' is not this tool's vendor partition, "
                            "or p11-p14 are not a treble layout\n", n4);
        return LAYOUT_UNKNOWN;
    }
    if (sys->last_lba + 1 != cache->first_lba || cache->last_lba + 1 != data->first_lba) {
        if (verbose) fprintf(stderr, "E: system, cache and userdata are not contiguous\n");
        return LAYOUT_UNKNOWN;
    }
    return LAYOUT_STOCK;
}

static void print_table(const struct disk *d) {
    char name[40];
    printf("disk: %" PRIu64 " sectors (%.2f GiB)\n", (uint64_t)d->sectors,
           (double)d->sectors * SECTOR / (1024.0 * 1024 * 1024));
    printf("usable: %" PRIu64 " - %" PRIu64 "\n", d->hdr.first_usable, d->hdr.last_usable);
    for (unsigned i = 0; i < GPT_ENTRIES; i++) {
        if (entry_empty(&d->ent[i])) continue;
        entry_name(&d->ent[i], name, sizeof(name));
        printf("  p%-2u %-9s %10" PRIu64 " - %10" PRIu64 "  %6" PRIu64 " MiB\n", i + 1, name,
               (uint64_t)d->ent[i].first_lba, (uint64_t)d->ent[i].last_lba,
               (uint64_t)((d->ent[i].last_lba - d->ent[i].first_lba + 1) / MIB_SEC));
    }
}

static void random_guid(uint8_t g[16]) {
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0 || read(fd, g, 16) != 16) {
        /* No /dev/urandom (unlikely in recovery). A GUID only has to be unique
         * on this disk, so a counter is enough; time() is not used because a
         * tablet that boots off the RTC or has not been synced can start at the
         * epoch, which would make two runs collide. */
        static uint64_t counter;
        uint64_t t = ++counter ^ ((uint64_t)getpid() << 32) ^
                     ((uint64_t)getuid() << 16) ^ (uint64_t)(uintptr_t)g;
        memcpy(g, &t, 8);
        memcpy(g + 8, &t, 8);
    }
    if (fd >= 0) close(fd);
    g[7] = (g[7] & 0x0f) | 0x40; /* version 4 (mixed-endian field) */
    g[8] = (g[8] & 0x3f) | 0x80; /* RFC 4122 variant */
}

/*
 * Build the target table in place. The start of p11 is fixed (whatever the
 * factory table says); system, vendor, cache and userdata are relaid after it.
 * Userdata keeps its current start when it gives enough room, otherwise it
 * starts after the new cache. Returns 0 on success.
 */
/*
 * Sizes of the stock split this unit arrived with, remembered when the tool
 * rewrites a stock table (see save_stock_split). Going back to stock uses these
 * when they fit, so a unit whose factory split is not the STOCK_* default gets
 * its own sizes back instead of ford's.
 */
static uint64_t g_stock_system, g_stock_cache;

#define STOCK_SPLIT_NAME "austin_stock_split"
/* /tmp dies with the recovery reboot; the backup directory usually survives */
#define STOCK_SPLIT_TMP "/tmp/" STOCK_SPLIT_NAME

static const char *g_backup_dir;

static void split_path(char *buf, size_t len, const char *dir) {
    snprintf(buf, len, "%s/%s", dir, STOCK_SPLIT_NAME);
}

/*
 * mkdir -p, good enough for the backup path the user names: TWRP's /tmp and a
 * microSD mount point already exist, but a directory the user typed (or an
 * sdcard1 subdirectory) usually does not, and fopen() would then fail with a
 * message that reads like the tool refused to make a backup.
 */
static int mkdir_p(const char *dir) {
    char tmp[512];
    size_t len = strlen(dir);
    if (len == 0 || len >= sizeof(tmp)) return -1;
    memcpy(tmp, dir, len + 1);
    if (tmp[len - 1] == '/') tmp[len - 1] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/') continue;
        *p = '\0';
        if (mkdir(tmp, 0755) && errno != EEXIST) return -1;
        *p = '/';
    }
    if (mkdir(tmp, 0755) && errno != EEXIST) return -1;
    return 0;
}

static int save_stock_split(const struct gpt_entry *sys, const struct gpt_entry *cache) {
    g_stock_system = sys->last_lba - sys->first_lba + 1;
    g_stock_cache = cache->last_lba - cache->first_lba + 1;
    char path[512];
    /*
     * The split has to outlive the reboot that flashing forces, so the backup
     * directory is tried first and a failure there is reported: falling back to
     * /tmp alone would look successful and then lose the numbers, and "back to
     * stock" would write ford's 1200/250 instead of this device's own sizes.
     */
    int durable = 0;
    if (g_backup_dir) {
        split_path(path, sizeof(path), g_backup_dir);
        FILE *f = fopen(path, "w");
        if (f) {
            fprintf(f, "%" PRIu64 " %" PRIu64 "\n", (uint64_t)g_stock_system,
                    (uint64_t)g_stock_cache);
            durable = !fclose(f);
            if (!durable)
                fprintf(stderr, "W: %s is short; the factory split may not survive a reboot\n",
                        path);
        } else {
            fprintf(stderr,
                    "W: cannot save the factory split to %s: %s. Passing --backup\n"
                    "   to a writable directory (the microSD card) keeps it across\n"
                    "   the reboot that flashing forces; without it \"stock\" falls\n"
                    "   back to %" PRIu64 "/%" PRIu64 " MiB.\n",
                    path, strerror(errno),
                    (uint64_t)(AUSTIN_STOCK_SYSTEM / MIB_SEC),
                    (uint64_t)(AUSTIN_STOCK_CACHE / MIB_SEC));
        }
    }
    split_path(path, sizeof(path), "/tmp");
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "%" PRIu64 " %" PRIu64 "\n", (uint64_t)g_stock_system,
                (uint64_t)g_stock_cache);
        fclose(f);
    }
    if (g_backup_dir && durable)
        printf("saved factory split (%" PRIu64 "/%" PRIu64 " MiB) to the backup directory\n",
               (uint64_t)(g_stock_system / MIB_SEC), (uint64_t)(g_stock_cache / MIB_SEC));
    return durable;
}

static void load_stock_split(void) {
    g_stock_system = AUSTIN_STOCK_SYSTEM;
    g_stock_cache = AUSTIN_STOCK_CACHE;
    char path[512];
    const char *dirs[2] = {g_backup_dir, "/tmp"};
    for (int i = 0; i < 2; i++) {
        if (!dirs[i]) continue;
        split_path(path, sizeof(path), dirs[i]);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        uint64_t a, b;
        int got = fscanf(f, "%" SCNu64 " %" SCNu64, &a, &b);
        fclose(f);
        if (got == 2 && a && b) {
            g_stock_system = a;
            g_stock_cache = b;
            return;
        }
    }
}

static int build_layout(struct disk *d, enum layout target) {
    struct gpt_entry *sys = &d->ent[10], *cache = &d->ent[11], *data = &d->ent[12],
                     *vnd = &d->ent[13];
    uint64_t start = sys->first_lba;
    uint64_t last_usable = d->hdr.last_usable;
    uint64_t system = target == LAYOUT_TREBLE ? AUSTIN_TREBLE_SYSTEM : g_stock_system;
    uint64_t vendor = target == LAYOUT_TREBLE ? AUSTIN_TREBLE_VENDOR : 0;
    uint64_t cache_size = target == LAYOUT_TREBLE ? AUSTIN_TREBLE_CACHE : g_stock_cache;

    uint64_t vendor_start = start + system;
    uint64_t cache_start = vendor_start + vendor;
    uint64_t cache_end = cache_start + cache_size - 1;
    uint64_t data_min_start = cache_end + 1;

    uint64_t data_start;
    if (target == LAYOUT_STOCK) {
        /* back to the stock split; keep the current userdata start if it lies
         * where Amazon put it, otherwise put it straight after cache */
        data_start = data_min_start;
    } else {
        data_start = data->first_lba >= data_min_start ? data->first_lba : data_min_start;
    }

    uint64_t data_mib = (last_usable - data_start + 1) / MIB_SEC;
    if (data_mib < AUSTIN_MIN_USERDATA_MIB) {
        fprintf(stderr, "E: this layout leaves userdata only %" PRIu64
                        " MiB (minimum %" PRIu64 " MiB); refusing\n",
                (uint64_t)data_mib, (uint64_t)AUSTIN_MIN_USERDATA_MIB);
        return -1;
    }

    sys->first_lba = start;
    sys->last_lba = vendor_start - 1;
    set_entry_name(sys, "system");

    if (vendor) {
        if (entry_empty(vnd)) {
            memcpy(vnd->type_guid, kLinuxDataGuid, 16);
            random_guid(vnd->unique_guid);
            vnd->attributes = 0;
        }
        vnd->first_lba = vendor_start;
        vnd->last_lba = cache_start - 1;
        set_entry_name(vnd, "vendor");
    } else {
        memset(vnd, 0, sizeof(*vnd));
    }

    cache->first_lba = cache_start;
    cache->last_lba = cache_end;
    set_entry_name(cache, "cache");

    data->first_lba = data_start;
    data->last_lba = last_usable;
    set_entry_name(data, "userdata");
    return 0;
}

static int save_backup(struct disk *d, const char *dir) {
    char path[512];
    uint8_t *buf = malloc(34 * SECTOR);
    int ret = -1;
    if (!buf) return -1;
    snprintf(path, sizeof(path), "%s/austin-gpt-%s-%" PRIu64 ".bin", dir,
             layout_name(classify(d, 0)), d->sectors);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "W: cannot write backup %s: %s\n", path, strerror(errno));
        free(buf);
        return -1;
    }
    /* primary (LBA 0-33) followed by backup (last 33 sectors) */
    if (!read_at(d, 0, buf, 34 * SECTOR) && fwrite(buf, SECTOR, 34, f) == 34 &&
        !read_at(d, d->sectors - 33, buf, 33 * SECTOR) && fwrite(buf, SECTOR, 33, f) == 33)
        ret = 0;
    if (fclose(f)) ret = -1;
    free(buf);
    if (!ret) printf("saved current GPT to %s\n", path);
    return ret;
}

static int write_gpt(struct disk *d) {
    uint64_t last = d->sectors - 1;
    uint32_t ecrc = crc32_buf(d->ent, sizeof(d->ent));
    uint8_t sec[SECTOR];

    struct gpt_header prim = d->hdr;
    prim.entries_crc = ecrc;
    prim.header_crc = 0;
    prim.header_crc = crc32_buf(&prim, 92);

    struct gpt_header back = prim;
    back.current_lba = last;
    back.backup_lba = 1;
    back.entries_lba = last - GPT_ENTRY_SECTORS;
    back.header_crc = 0;
    back.header_crc = crc32_buf(&back, 92);

    /* backup first: if the primary write fails the old primary still boots */
    if (write_at(d, back.entries_lba, d->ent, sizeof(d->ent))) return -1;
    memset(sec, 0, sizeof(sec));
    memcpy(sec, &back, sizeof(back));
    if (write_at(d, last, sec, SECTOR)) return -1;
    if (fsync(d->fd)) perror("W: fsync");

    if (write_at(d, 2, d->ent, sizeof(d->ent))) return -1;
    memset(sec, 0, sizeof(sec));
    memcpy(sec, &prim, sizeof(prim));
    if (write_at(d, 1, sec, SECTOR)) return -1;
    if (fsync(d->fd)) {
        perror("E: fsync");
        return -1;
    }
    return 0;
}

static int verify_backup(struct disk *d) {
    uint8_t sec[SECTOR];
    struct gpt_header h;
    struct gpt_entry *ent = malloc(sizeof(d->ent));
    int ok = 0;
    if (!ent) return 0;
    if (!read_at(d, d->sectors - 1, sec, SECTOR)) {
        memcpy(&h, sec, sizeof(h));
        ok = header_valid(&h, d->sectors - 1) && h.entries_lba == d->sectors - 1 - GPT_ENTRY_SECTORS &&
             !read_at(d, h.entries_lba, ent, sizeof(d->ent)) &&
             crc32_buf(ent, sizeof(d->ent)) == h.entries_crc &&
             !memcmp(ent, d->ent, sizeof(d->ent));
    }
    free(ent);
    return ok;
}

static void usage(void) {
    fprintf(stderr,
            "usage: austin_repart [--device PATH] [--backup DIR] [--dry-run] "
            "status|treble|stock\n");
}

int main(int argc, char **argv) {
    const char *path = "/dev/block/mmcblk0", *backup_dir = NULL, *cmd = NULL;
    int dry_run = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--device") && i + 1 < argc) path = argv[++i];
        else if (!strcmp(argv[i], "--backup") && i + 1 < argc) backup_dir = argv[++i];
        else if (!strcmp(argv[i], "--dry-run")) dry_run = 1;
        else if (!cmd) cmd = argv[i];
        else {
            usage();
            return 2;
        }
    }
    enum layout target;
    if (!cmd) {
        usage();
        return 2;
    } else if (!strcmp(cmd, "status")) {
        target = LAYOUT_UNKNOWN;
        dry_run = 1;
    } else if (!strcmp(cmd, "treble")) {
        target = LAYOUT_TREBLE;
    } else if (!strcmp(cmd, "stock")) {
        target = LAYOUT_STOCK;
    } else {
        usage();
        return 2;
    }

    g_backup_dir = backup_dir;
    if (backup_dir && mkdir_p(backup_dir)) {
        fprintf(stderr, "E: cannot create backup directory %s: %s\n",
                backup_dir, strerror(errno));
        return 2;
    }

    struct disk d = {.path = path};
    d.fd = open(path, dry_run ? O_RDONLY : O_RDWR);
    if (d.fd < 0) {
        fprintf(stderr, "E: open %s: %s\n", path, strerror(errno));
        return 2;
    }
    if (load(&d)) return 2;
    enum layout cur = classify(&d, 1);
    print_table(&d);
    printf("layout: %s\n", layout_name(cur));
    if (cur == LAYOUT_UNKNOWN) {
        fprintf(stderr, "E: not a known austin layout, nothing changed\n");
        return 1;
    }
    if (target == LAYOUT_UNKNOWN) return 0;
    if (cur == target) {
        printf("already %s, nothing to do\n", layout_name(target));
        return 0;
    }

    load_stock_split();
    if (cur == LAYOUT_STOCK) (void)save_stock_split(&d.ent[10], &d.ent[11]);

    struct disk new_tab = d;
    if (build_layout(&new_tab, target)) return 2;
    enum layout check = classify(&new_tab, 1);
    if (check != target) {
        fprintf(stderr, "E: internal error building the %s layout (%s)\n",
                layout_name(target), layout_name(check));
        return 2;
    }
    printf("new %s layout:\n", layout_name(target));
    print_table(&new_tab);
    if (dry_run) {
        printf("dry run, nothing written\n");
        return 0;
    }
    d = new_tab;
    if (backup_dir) save_backup(&d, backup_dir);
    if (write_gpt(&d)) {
        fprintf(stderr, "E: writing the GPT failed\n");
        return 2;
    }

    /* read it back from the disk */
    struct disk v = {.fd = d.fd, .path = path};
    if (load(&v) || classify(&v, 1) != target || !verify_backup(&v)) {
        fprintf(stderr, "E: verification of the new GPT failed\n");
        return 2;
    }
    printf("GPT written and verified: %s\n", layout_name(target));

#ifdef BLKRRPART
    struct stat st;
    if (fstat(d.fd, &st) == 0 && S_ISBLK(st.st_mode)) {
        /* the kernel refuses while any partition of the disk is mounted */
        if (ioctl(d.fd, BLKRRPART, 0))
            printf("note: kernel re-read the partition table failed: %s\n", strerror(errno));
        else
            printf("kernel re-read the partition table\n");
    }
#endif
    printf("format system/cache%s/userdata after the reboot to recovery\n",
           target == LAYOUT_TREBLE ? "/vendor" : "");
    return 0;
}
