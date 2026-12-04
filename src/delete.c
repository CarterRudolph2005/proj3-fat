/*
 * Part 6: Delete -- rm and rmdir.
 *
 * To avoid orphaned data, a file's clusters are released before its directory
 * entry is marked deleted. The chain is freed from the head using a temporary
 * variable (the slides' "even easier way"): read the current cluster's FAT
 * entry, save the next cluster, set the entry to 0x00000000, move on.
 *
 * Deletion marker: the slides list 0x5E, but the FAT specification, the
 * Part 2 slides ("deleted entries ... 0x00 or 0xE5") and entry_is_visible()
 * all use 0xE5. 0x5E is '^', which ls would print as part of a name, so we
 * write 0xE5 when live entries follow and 0x00 when none do.
 */
#include <string.h>
#include "commands.h"

int dir_find_slot(FileSystem *fs, uint32_t dir_cluster, const char *name,
                  EntrySlot *slot) {
    uint8_t target[NAME_LEN];
    DirectoryIterator it;
    DirEntry e;
    long pos;
    int nlfn = 0;

    if (name_to_fat(name, target) != 0) return 0;

    dir_iter_begin(fs, &it, dir_cluster);
    while (dir_iter_next(fs, &it, &e, &pos)) {
        if (e.DIR_Name[0] == DIR_END) break;
        if (e.DIR_Name[0] != DIR_DELETED && e.DIR_Attr == ATTR_LONG_NAME) {
            /* LFN entries sit right before the short entry they belong to */
            if (nlfn == MAX_LFN_ENTRIES) {
                memmove(slot->lfn, slot->lfn + 1, (nlfn - 1) * sizeof(long));
                nlfn--;
            }
            slot->lfn[nlfn++] = pos;
            continue;
        }
        if (entry_is_visible(&e) && memcmp(e.DIR_Name, target, NAME_LEN) == 0) {
            slot->entry = e;
            slot->offset = pos;
            slot->nlfn = nlfn;
            slot->after = it;
            return 1;
        }
        nlfn = 0;               /* any other entry ends the LFN run */
    }
    return 0;
}

int dir_remove_slot(FileSystem *fs, const EntrySlot *slot) {
    DirectoryIterator it = slot->after;
    DirEntry e;
    uint8_t mark = DIR_END;

    /* 0x00 means "this and every later slot is free", so only use it when
     * nothing live follows; otherwise mark just this slot with 0xE5 */
    while (dir_iter_next(fs, &it, &e, NULL)) {
        if (e.DIR_Name[0] == DIR_END) break;
        if (e.DIR_Name[0] != DIR_DELETED) {
            mark = DIR_DELETED;
            break;
        }
    }

    int ok = 1;
    for (int i = 0; i < slot->nlfn; i++) {
        ok = image_write(fs, slot->lfn[i], &mark, 1) && ok;
    }
    return image_write(fs, slot->offset, &mark, 1) && ok;
}

int free_cluster_chain(FileSystem *fs, uint32_t first) {
    uint32_t max = max_cluster(fs);
    uint32_t c = first;

    /* EOC, free (0), reserved and bad-cluster values all end the loop.
     * A corrupt chain that loops back reaches an entry already set to 0. */
    while (c >= 2 && c <= max) {
        uint32_t next = fat_next_cluster(fs, c);    /* save before clearing */
        if (!fat_set_cluster(fs, c, 0)) return 0;
        c = next;
    }
    return 1;
}

void cmd_rm(FileSystem *fs, const char *name) {
    EntrySlot slot;

    if (!dir_find_slot(fs, fs->cwd_cluster, name, &slot)) {
        printf("Error: %s does not exist\n", name);
        return;
    }
    if (slot.entry.DIR_Attr & ATTR_DIRECTORY) {
        printf("Error: %s is a directory (use rmdir)\n", name);
        return;
    }
    if (find_open_file(fs, slot.offset)) {
        printf("Error: %s is open; close it first\n", name);
        return;
    }
    /* release the data first, then the entry, so nothing is orphaned */
    if (!free_cluster_chain(fs, entry_cluster(&slot.entry))) {
        printf("Error: cannot free clusters of %s\n", name);
        return;
    }
    if (!dir_remove_slot(fs, &slot)) {
        printf("Error: cannot remove directory entry for %s\n", name);
    }
}

/* 1 if directory DIR holds nothing but "." and "..". */
static int dir_is_empty(FileSystem *fs, uint32_t dir) {
    DirectoryIterator it;
    DirEntry e;

    dir_iter_begin(fs, &it, dir);
    while (dir_iter_next(fs, &it, &e, NULL)) {
        if (e.DIR_Name[0] == DIR_END) break;
        if (!entry_is_visible(&e)) continue;
        if (memcmp(e.DIR_Name, ".          ", NAME_LEN) == 0 ||
            memcmp(e.DIR_Name, "..         ", NAME_LEN) == 0) continue;
        return 0;
    }
    return 1;
}

void cmd_rmdir(FileSystem *fs, const char *name) {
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
        printf("Error: %s is not a directory\n", name);
        return;
    }
    /* a directory always owns a cluster; 0 would make us scan the root */
    uint32_t c = entry_cluster(&slot.entry);
    if (c < 2 || c > max_cluster(fs) || c == fs->bpb.BPB_RootClus) {
        printf("Error: %s has an invalid cluster\n", name);
        return;
    }
    if (!dir_is_empty(fs, c)) {
        printf("Error: %s is not empty\n", name);
        return;
    }
    if (!free_cluster_chain(fs, c)) {
        printf("Error: cannot free clusters of %s\n", name);
        return;
    }
    if (!dir_remove_slot(fs, &slot)) {
        printf("Error: cannot remove directory entry for %s\n", name);
    }
}
