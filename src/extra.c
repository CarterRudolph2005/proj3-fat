/*
 * Extra credit: dump and rm -r.
 *
 * dump FILENAME prints a file's bytes in the same layout as `hexdump -C`
 * (offset, 16 hex bytes, ASCII column), without needing the file open.
 *
 * rm -r DIRNAME deletes a directory and everything below it. It first walks
 * the tree to make sure no file inside is open (so nothing is half-deleted),
 * then walks it again freeing every file's and subdirectory's cluster chain
 * bottom-up, and finally frees the directory itself and marks its entry
 * deleted, reusing the Part 6 helpers.
 */
#include <stdlib.h>
#include <string.h>
#include "commands.h"

#define MAX_TREE_DEPTH 256      // guards against directory loops in a bad image

/* Prints one hexdump -C line for N (<= 16) bytes starting at file offset POS. */
static void dump_line(uint32_t pos, const unsigned char *b, uint32_t n) {
    printf("%08x  ", pos);
    for (uint32_t i = 0; i < 16; i++) {
        if (i < n) printf("%02x ", b[i]);
        else printf("   ");
        if (i == 7) putchar(' ');
    }
    printf(" |");
    for (uint32_t i = 0; i < n; i++) {
        putchar(b[i] >= 0x20 && b[i] < 0x7f ? b[i] : '.');
    }
    printf("|\n");
}

void cmd_dump(FileSystem *fs, const char *name) {
    DirEntry e;

    if (!dir_find(fs, fs->cwd_cluster, name, &e, NULL)) {
        printf("Error: %s does not exist\n", name);
        return;
    }
    if (e.DIR_Attr & ATTR_DIRECTORY) {
        printf("Error: %s is a directory\n", name);
        return;
    }

    uint32_t bpc = bytes_per_cluster(fs), max = max_cluster(fs);
    uint32_t c = entry_cluster(&e), size = e.DIR_FileSize, pos = 0;
    unsigned char line[16];
    uint32_t fill = 0;          /* bytes collected for the current line */
    unsigned char *buf = malloc(bpc);
    if (!buf) {
        printf("Error: out of memory\n");
        return;
    }

    /* read the file cluster by cluster, following its chain in the FAT */
    while (pos < size && c >= 2 && c <= max) {
        uint32_t n = size - pos < bpc ? size - pos : bpc;
        if (fseek(fs->img, cluster_offset(fs, c), SEEK_SET) ||
            fread(buf, 1, n, fs->img) != n) break;
        for (uint32_t i = 0; i < n; i++) {
            line[fill++] = buf[i];
            if (fill == 16) {
                dump_line(pos + i + 1 - 16, line, 16);
                fill = 0;
            }
        }
        pos += n;
        c = fat_next_cluster(fs, c);
    }
    free(buf);
    if (fill) dump_line(pos - fill, line, fill);
    if (pos < size) printf("Error: could only read %u of %u bytes\n", pos, size);
    if (size > 0) printf("%08x\n", pos);
}

/*
 * Walks every entry below directory DIR. With DELETE == 0 it only checks that
 * no file in the tree is open; with DELETE == 1 it frees every file's and
 * subdirectory's cluster chain (children before their parent directory).
 * Returns 1 on success, 0 if something blocks or fails (message printed).
 */
static int walk_tree(FileSystem *fs, uint32_t dir, int depth, int delete) {
    DirectoryIterator it;
    DirEntry e;
    long pos;
    uint32_t max = max_cluster(fs);

    if (depth > MAX_TREE_DEPTH) {
        printf("Error: directory tree too deep (corrupt image?)\n");
        return 0;
    }
    dir_iter_begin(fs, &it, dir);
    while (dir_iter_next(fs, &it, &e, &pos)) {
        if (e.DIR_Name[0] == DIR_END) break;
        if (!entry_is_visible(&e)) continue;
        if (memcmp(e.DIR_Name, ".          ", NAME_LEN) == 0 ||
            memcmp(e.DIR_Name, "..         ", NAME_LEN) == 0) continue;

        uint32_t c = entry_cluster(&e);
        if (e.DIR_Attr & ATTR_DIRECTORY) {
            /* never descend into the root, cluster 0 or this directory */
            if (c < 2 || c > max || c == fs->bpb.BPB_RootClus || c == dir) {
                printf("Error: bad directory cluster in tree\n");
                return 0;
            }
            if (!walk_tree(fs, c, depth + 1, delete)) return 0;
        } else if (!delete && find_open_file(fs, pos)) {
            char shown[NAME_LEN + 1];
            name_from_fat(e.DIR_Name, shown);
            printf("Error: %s is open; close it first\n", shown);
            return 0;
        }
        if (delete && !free_cluster_chain(fs, c)) {
            printf("Error: cannot free clusters\n");
            return 0;
        }
    }
    return 1;
}

void cmd_rm_recursive(FileSystem *fs, const char *name) {
    EntrySlot slot;

    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        printf("Error: cannot remove %s\n", name);
        return;
    }
    if (!dir_find_slot(fs, fs->cwd_cluster, name, &slot)) {
        printf("Error: %s does not exist\n", name);
        return;
    }
    if (!(slot.entry.DIR_Attr & ATTR_DIRECTORY)) {
        cmd_rm(fs, name);       /* like rm -r on a plain file */
        return;
    }
    uint32_t c = entry_cluster(&slot.entry);
    if (c < 2 || c > max_cluster(fs) || c == fs->bpb.BPB_RootClus) {
        printf("Error: %s has an invalid cluster\n", name);
        return;
    }
    /* check the whole tree first so an open file stops us before any change */
    if (!walk_tree(fs, c, 0, 0)) return;
    if (!walk_tree(fs, c, 0, 1) || !free_cluster_chain(fs, c)) {
        printf("Error: could not free all of %s\n", name);
        return;
    }
    if (!dir_remove_slot(fs, &slot)) {
        printf("Error: cannot remove directory entry for %s\n", name);
    }
}
