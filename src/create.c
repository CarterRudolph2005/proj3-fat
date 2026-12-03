#include <stdlib.h>
#include <string.h>
#include "commands.h"

uint32_t max_cluster(FileSystem *fs) {
    uint32_t count = (fs->bpb.BPB_TotSec32 - fs->first_data_sector) /
                     fs->bpb.BPB_SecPerClus;
    uint32_t entries = fs->bpb.BPB_FATSz32 * fs->bpb.BPB_BytsPerSec / 4;
    return count + 1 < entries ? count + 1 : entries - 1;
}

int image_write(FileSystem *fs, long pos, const void *data, size_t size) {
    return fseek(fs->img, pos, SEEK_SET) == 0 &&
           fwrite(data, 1, size, fs->img) == size && fflush(fs->img) == 0;
}

/* Update all mirrored FATs, preserving the reserved high four bits. */
int fat_set_cluster(FileSystem *fs, uint32_t cluster, uint32_t value) {
    if (cluster < 2 || cluster > max_cluster(fs)) return 0;
    for (unsigned i = 0; i < fs->bpb.BPB_NumFATs; i++) {
        long pos = ((long)fs->bpb.BPB_RsvdSecCnt +
                    (long)i * fs->bpb.BPB_FATSz32) * fs->bpb.BPB_BytsPerSec +
                   (long)cluster * 4;
        uint32_t old;
        if (fseek(fs->img, pos, SEEK_SET) || fread(&old, 4, 1, fs->img) != 1)
            return 0;
        old = (old & ~FAT_MASK) | (value & FAT_MASK);
        if (!image_write(fs, pos, &old, 4)) return 0;
    }
    return 1;
}

/* Reserve a free cluster and clear its contents before use. */
uint32_t allocate_cluster(FileSystem *fs) {
    for (uint32_t c = 2; c <= max_cluster(fs); c++) {
        if (fat_next_cluster(fs, c) != 0) continue;
        uint32_t size = bytes_per_cluster(fs);
        void *zero = calloc(1, size);
        if (!zero) return 0;
        int ok = image_write(fs, cluster_offset(fs, c), zero, size);
        free(zero);
        if (!ok || !fat_set_cluster(fs, c, FAT_MASK)) return 0;
        return c;
    }
    return 0;
}

static void set_cluster(DirEntry *e, uint32_t c) {
    e->DIR_FstClusHI = c >> 16;
    e->DIR_FstClusLO = c & 0xffff;
}

/* Find a reusable directory slot, growing the chain if it is full. */
static int insert_entry(FileSystem *fs, const DirEntry *entry) {
    DirectoryIterator it;
    DirEntry old;
    long pos;
    dir_iter_begin(fs, &it, fs->cwd_cluster);
    while (dir_iter_next(fs, &it, &old, &pos)) {
        if (old.DIR_Name[0] == DIR_DELETED || old.DIR_Name[0] == DIR_END) {
            if (old.DIR_Name[0] == DIR_END) {
                /* Preserve the end marker if there is another slot. */
                DirectoryIterator next = it;
                DirEntry unused;
                long next_pos;
                uint8_t end = 0;
                if (dir_iter_next(fs, &next, &unused, &next_pos) &&
                    !image_write(fs, next_pos, &end, 1)) return 0;
            }
            return image_write(fs, pos, entry, sizeof(*entry));
        }
    }
    uint32_t tail = it.cluster;
    if (fat_next_cluster(fs, tail) < FAT_EOC) return 0;
    uint32_t c = allocate_cluster(fs);
    if (!c) return 0;
    if (!image_write(fs, cluster_offset(fs, c), entry, sizeof(*entry)) ||
        !fat_set_cluster(fs, tail, c)) {
        fat_set_cluster(fs, c, 0);
        return 0;
    }
    return 1;
}

static void create_entry(FileSystem *fs, const char *name, int directory) {
    DirEntry e = {0};
    if (name_to_fat(name, e.DIR_Name) || !strcmp(name, ".") ||
        !strcmp(name, "..") ||
        strpbrk(name, "\"*+,/:;<=>?[\\]|")) {
        printf("Error: invalid name\n");
        return;
    }
    if (dir_find(fs, fs->cwd_cluster, name, NULL, NULL)) {
        printf("Error: %s already exists\n", name);
        return;
    }
    e.DIR_Attr = directory ? ATTR_DIRECTORY : 0x20;
    uint32_t c = 0;
    if (directory) {
        c = allocate_cluster(fs);
        if (!c) { printf("Error: cannot allocate directory\n"); return; }
        set_cluster(&e, c);
        DirEntry dots[2] = {0};
        name_to_fat(".", dots[0].DIR_Name);
        name_to_fat("..", dots[1].DIR_Name);
        dots[0].DIR_Attr = dots[1].DIR_Attr = ATTR_DIRECTORY;
        set_cluster(&dots[0], c);
        set_cluster(&dots[1], fs->cwd_cluster == fs->bpb.BPB_RootClus ?
                    0 : fs->cwd_cluster);
        if (!image_write(fs, cluster_offset(fs, c), dots, sizeof(dots))) {
            fat_set_cluster(fs, c, 0);
            printf("Error: cannot initialize directory\n");
            return;
        }
    }
    if (!insert_entry(fs, &e)) {
        if (c) fat_set_cluster(fs, c, 0);
        printf("Error: cannot create directory entry\n");
    }
}

void cmd_mkdir(FileSystem *fs, const char *name) { create_entry(fs, name, 1); }
void cmd_creat(FileSystem *fs, const char *name) { create_entry(fs, name, 0); }
