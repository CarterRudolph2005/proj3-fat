#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "commands.h"

/* Identify files by their directory entry position, not just their name. */
OpenFile *find_open_file(FileSystem *fs, long entry_offset) {
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (fs->open_files[i].used && fs->open_files[i].entry_offset == entry_offset)
            return &fs->open_files[i];
    }
    return NULL;
}

static int lookup_file(FileSystem *fs, const char *name, DirEntry *e, long *pos) {
    if (!dir_find(fs, fs->cwd_cluster, name, e, pos)) {
        printf("Error: %s does not exist\n", name);
        return 0;
    }
    if (e->DIR_Attr & ATTR_DIRECTORY) {
        printf("Error: %s is a directory\n", name);
        return 0;
    }
    return 1;
}

void cmd_open(FileSystem *fs, const char *name, const char *mode) {
    DirEntry e;
    long pos;
    if (strcmp(mode, "-r") && strcmp(mode, "-w") &&
        strcmp(mode, "-rw") && strcmp(mode, "-wr")) {
        printf("Error: invalid mode\n"); return;
    }
    if (!lookup_file(fs, name, &e, &pos)) return;
    if (find_open_file(fs, pos)) { printf("Error: file already opened\n"); return; }
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        OpenFile *f = &fs->open_files[i];
        if (f->used) continue;
        f->used = 1;
        f->entry_offset = pos;
        f->offset = 0;
        name_from_fat(e.DIR_Name, f->name);
        strcpy(f->mode, mode);
        strcpy(f->path, fs->cwd_path);
        strcat(f->path, "/");
        strcat(f->path, f->name);
        return;
    }
    printf("Error: open file table is full\n");
}

static OpenFile *lookup_open(FileSystem *fs, const char *name, DirEntry *e) {
    long pos;
    if (!lookup_file(fs, name, e, &pos)) return NULL;
    OpenFile *f = find_open_file(fs, pos);
    if (!f) printf("Error: file is not opened\n");
    return f;
}

void cmd_close(FileSystem *fs, const char *name) {
    DirEntry e;
    OpenFile *f = lookup_open(fs, name, &e);
    if (f) memset(f, 0, sizeof(*f));
}

void cmd_lsof(FileSystem *fs) {
    int count = 0;
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        OpenFile *f = &fs->open_files[i];
        if (!f->used) continue;
        if (!count++) printf("Index Name Mode Offset Path\n");
        printf("%d %s %s %u %s\n", i, f->name, f->mode, f->offset, f->path);
    }
    if (!count) printf("No files opened\n");
}

static int parse_number(const char *s, uint32_t *n) {
    if (!*s || strspn(s, "0123456789") != strlen(s)) return 0;
    errno = 0;
    unsigned long long v = strtoull(s, NULL, 10);
    if (errno || v > UINT32_MAX) return 0;
    *n = (uint32_t)v;
    return 1;
}

void cmd_lseek(FileSystem *fs, const char *name, const char *offset) {
    DirEntry e;
    uint32_t n;
    OpenFile *f = lookup_open(fs, name, &e);
    if (!f) return;
    if (!parse_number(offset, &n) || n > e.DIR_FileSize) {
        printf("Error: invalid offset\n"); return;
    }
    f->offset = n;
}

void cmd_read(FileSystem *fs, const char *name, const char *size) {
    DirEntry e;
    uint32_t n;
    OpenFile *f = lookup_open(fs, name, &e);
    if (!f) return;
    if (!strchr(f->mode, 'r')) { printf("Error: file not opened for reading\n"); return; }
    if (!parse_number(size, &n)) { printf("Error: invalid size\n"); return; }
    uint32_t remaining = f->offset < e.DIR_FileSize ? e.DIR_FileSize - f->offset : 0;
    if (n > remaining) n = remaining;
    if (!n) { putchar('\n'); return; }
    uint32_t bpc = bytes_per_cluster(fs), c = entry_cluster(&e);
    uint32_t skip = f->offset / bpc, within = f->offset % bpc;
    uint32_t max = max_cluster(fs);
    while (skip && c >= 2 && c <= max) { c = fat_next_cluster(fs, c); skip--; }
    unsigned char buf[4096];
    while (n && c >= 2 && c <= max) {
        uint32_t chunk = bpc - within;
        if (chunk > n) chunk = n;
        if (chunk > sizeof(buf)) chunk = sizeof(buf);
        if (fseek(fs->img, cluster_offset(fs, c) + within, SEEK_SET) ||
            fread(buf, 1, chunk, fs->img) != chunk) break;
        fwrite(buf, 1, chunk, stdout);
        f->offset += chunk;
        n -= chunk;
        within += chunk;
        if (within == bpc) { c = fat_next_cluster(fs, c); within = 0; }
    }
    putchar('\n');
    if (n) printf("Error: incomplete file read\n");
}
