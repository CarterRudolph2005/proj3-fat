/*
 * Part 5: Update -- write, rename and mv.
 *
 * write follows the algorithm from the Implementation 2 slides: start at the
 * file's first cluster, skip to the cluster holding the current offset, and
 * write until the end of the cluster or the string. When more data remains,
 * the FAT gives the next cluster; at end of chain (EOC) a free cluster is
 * found by a linear FAT search, the old cluster is pointed at it, and it is
 * marked EOC. Chains are always followed through the FAT, never by assuming
 * that cluster numbers are consecutive, so fragmented files work.
 */
#include <stddef.h>
#include <string.h>
#include "commands.h"

int parse_write_args(char *line, char **name, char **text) {
    char *p = line;

    /* skip the command word ("write") */
    while (*p == ' ') p++;
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;

    /* FILENAME: one token */
    if (!*p || *p == '"') return 0;
    *name = p;
    while (*p && *p != ' ') p++;
    if (!*p) return 0;          /* no STRING given */
    *p++ = '\0';
    while (*p == ' ') p++;

    if (*p == '"') {
        /* "STRING": everything up to the last quote, spaces included */
        char *close = strrchr(p + 1, '"');
        if (!close) return 0;
        for (char *q = close + 1; *q; q++) {
            if (*q != ' ') return 0;    /* junk after the closing quote */
        }
        *close = '\0';
        *text = p + 1;
        return 1;
    }

    /* also accept a single unquoted word */
    if (!*p) return 0;
    *text = p;
    while (*p && *p != ' ' && *p != '"') p++;
    char *end = p;
    while (*p == ' ') p++;
    if (*p) return 0;           /* more than one word needs quotes */
    *end = '\0';
    return 1;
}

static void set_first_cluster(DirEntry *e, uint32_t c) {
    e->DIR_FstClusHI = (uint16_t)(c >> 16);
    e->DIR_FstClusLO = (uint16_t)(c & 0xFFFF);
}

/*
 * Returns the cluster after C in its chain. If C is the last cluster (EOC),
 * allocates a free cluster (allocate_cluster marks it EOC), links C to it
 * and returns it. Returns 0 on allocation/I/O failure or a corrupt chain.
 */
static uint32_t next_or_extend(FileSystem *fs, uint32_t c) {
    uint32_t next = fat_next_cluster(fs, c);

    if (next >= 2 && next <= max_cluster(fs)) {
        return next;            /* already allocated: follow the chain */
    }
    if (next < FAT_EOC) {
        return 0;               /* free, reserved or bad value: corrupt chain */
    }
    uint32_t added = allocate_cluster(fs);
    if (!added) {
        return 0;
    }
    if (!fat_set_cluster(fs, c, added)) {
        fat_set_cluster(fs, added, 0);  /* give it back rather than orphan it */
        return 0;
    }
    return added;
}

void cmd_write(FileSystem *fs, const char *name, const char *text) {
    DirEntry e;
    OpenFile *f = lookup_open(fs, name, &e);   /* exists, not a dir, opened */
    if (!f) return;
    if (!strchr(f->mode, 'w')) {
        printf("Error: file not opened for writing\n");
        return;
    }
    /* lseek and read keep offset <= size, so this only guards corruption */
    if (f->offset > e.DIR_FileSize) {
        printf("Error: invalid offset\n");
        return;
    }
    size_t text_len = strlen(text);
    if (text_len > (size_t)(UINT32_MAX - f->offset)) {
        printf("Error: write would exceed the FAT32 file size limit\n");
        return;
    }
    uint32_t len = (uint32_t)text_len;
    if (len == 0) return;

    uint32_t bpc = bytes_per_cluster(fs);
    uint32_t c = entry_cluster(&e);

    /* creat makes files with no clusters; give the file its first one */
    if (c == 0) {
        c = allocate_cluster(fs);
        if (!c) {
            printf("Error: no free clusters\n");
            return;
        }
        set_first_cluster(&e, c);
        if (!image_write(fs, f->entry_offset, &e, sizeof(e))) {
            fat_set_cluster(fs, c, 0);
            printf("Error: cannot update directory entry\n");
            return;
        }
    }

    /* walk the FAT to the cluster that holds the current offset */
    for (uint32_t skip = f->offset / bpc; skip > 0 && c != 0; skip--) {
        c = next_or_extend(fs, c);
    }

    /* write cluster by cluster, extending the chain as needed */
    uint32_t within = f->offset % bpc;
    uint32_t done = 0;
    while (c != 0) {
        uint32_t chunk = bpc - within;
        if (chunk > len - done) chunk = len - done;
        if (!image_write(fs, cluster_offset(fs, c) + within, text + done, chunk)) {
            break;
        }
        done += chunk;
        within = 0;
        if (done == len) break;
        c = next_or_extend(fs, c);
    }

    /* record what was written (even after an error) so size matches data */
    f->offset += done;
    if (f->offset > e.DIR_FileSize) {
        e.DIR_FileSize = f->offset;
    }
    e.DIR_Attr |= ATTR_ARCHIVE;
    if (!image_write(fs, f->entry_offset, &e, sizeof(e))) {
        printf("Error: cannot update directory entry\n");
    }
    if (done < len) {
        printf("Error: incomplete write (%u of %u bytes)\n", done, len);
    }
}

/* Same naming rule creat/mkdir apply in create.c. */
static int valid_new_name(const char *name, uint8_t raw[NAME_LEN]) {
    return name_to_fat(name, raw) == 0 &&
           strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
           strpbrk(name, "\"*+,/:;<=>?[\\]|") == NULL;
}

/* 1 if any open file lives somewhere below directory entry DIR of the cwd. */
static int open_below(FileSystem *fs, const DirEntry *dir) {
    char shown[NAME_LEN + 1];
    char prefix[sizeof(fs->cwd_path) + NAME_LEN + 3];

    /* open-file paths are cwd_path + "/" + name, as built by cmd_open */
    name_from_fat(dir->DIR_Name, shown);
    snprintf(prefix, sizeof(prefix), "%s/%s/", fs->cwd_path, shown);
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (fs->open_files[i].used &&
            strncmp(fs->open_files[i].path, prefix, strlen(prefix)) == 0) return 1;
    }
    return 0;
}

/*
 * Finds NAME in the cwd for rename/mv (VERB is used in messages). Fails with a
 * message for "." / "..", a missing entry, an open file, or a directory that
 * has an open file inside it.
 */
static int find_closed_entry(FileSystem *fs, const char *name, const char *verb,
                             EntrySlot *slot) {
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        printf("Error: cannot %s %s\n", verb, name);
        return 0;
    }
    if (!dir_find_slot(fs, fs->cwd_cluster, name, slot)) {
        printf("Error: %s does not exist\n", name);
        return 0;
    }
    if (find_open_file(fs, slot->offset)) {
        printf("Error: %s is open; close it first\n", name);
        return 0;
    }
    if ((slot->entry.DIR_Attr & ATTR_DIRECTORY) && open_below(fs, &slot->entry)) {
        printf("Error: a file inside %s is open; close it first\n", name);
        return 0;
    }
    return 1;
}

/* Gives the entry in SLOT the name NEW_NAME, keeping everything else. */
static void rename_entry(FileSystem *fs, const EntrySlot *slot, const char *new_name) {
    uint8_t raw[NAME_LEN];

    if (!valid_new_name(new_name, raw)) {
        printf("Error: invalid name\n");
        return;
    }
    if (dir_find(fs, fs->cwd_cluster, new_name, NULL, NULL)) {
        printf("Error: %s already exists\n", new_name);
        return;
    }

    /* only DIR_Name changes: clusters, size, attributes and dates are kept */
    if (!image_write(fs, slot->offset, raw, NAME_LEN)) {
        printf("Error: cannot update directory entry\n");
        return;
    }
    /* the old long name no longer describes the entry, so retire it */
    uint8_t mark = DIR_DELETED;
    for (int i = 0; i < slot->nlfn; i++) {
        if (!image_write(fs, slot->lfn[i], &mark, 1)) {
            printf("Error: cannot remove old long name\n");
            return;
        }
    }
}

void cmd_rename(FileSystem *fs, const char *name, const char *new_name) {
    EntrySlot slot;
    if (find_closed_entry(fs, name, "rename", &slot)) {
        rename_entry(fs, &slot, new_name);
    }
}

/*
 * Moves the entry in SLOT into directory DIR (cluster number, 0 = root),
 * keeping its name, clusters and size. The new entry is written before the
 * old one is removed, so a failure can never lose the file.
 */
static void move_entry(FileSystem *fs, const EntrySlot *slot, uint32_t dir,
                       const char *dest) {
    uint32_t root = fs->bpb.BPB_RootClus;
    uint32_t own = entry_cluster(&slot->entry);
    int is_dir = (slot->entry.DIR_Attr & ATTR_DIRECTORY) != 0;
    char shown[NAME_LEN + 1];

    if (dir == 0) dir = root;
    name_from_fat(slot->entry.DIR_Name, shown);
    if (is_dir && own == dir) {
        printf("Error: cannot move %s into itself\n", shown);
        return;
    }
    if (dir_find(fs, dir, shown, NULL, NULL)) {
        printf("Error: %s already exists in %s\n", shown, dest);
        return;
    }
    if (!dir_insert_entry(fs, dir, &slot->entry)) {
        printf("Error: cannot add %s to %s\n", shown, dest);
        return;
    }
    if (is_dir) {
        /* a moved directory's ".." must point at its new parent (0 = root) */
        long dotdot;
        uint32_t parent = (dir == root) ? 0 : dir;
        uint16_t hi = (uint16_t)(parent >> 16), lo = (uint16_t)(parent & 0xFFFF);
        if (!dir_find(fs, own, "..", NULL, &dotdot) ||
            !image_write(fs, dotdot + offsetof(DirEntry, DIR_FstClusHI), &hi, 2) ||
            !image_write(fs, dotdot + offsetof(DirEntry, DIR_FstClusLO), &lo, 2)) {
            printf("Error: cannot update .. of %s\n", shown);
        }
    }
    if (!dir_remove_slot(fs, slot)) {
        printf("Error: cannot remove old entry for %s\n", shown);
    }
}

void cmd_mv(FileSystem *fs, const char *name, const char *dest) {
    EntrySlot slot;
    DirEntry target;

    if (!find_closed_entry(fs, name, "move", &slot)) return;
    if (strcmp(dest, ".") == 0) {
        printf("Error: %s is already in this directory\n", name);
        return;
    }
    if (!dir_find(fs, fs->cwd_cluster, dest, &target, NULL)) {
        if (strcmp(dest, "..") == 0) {
            printf("Error: the root directory has no parent\n");
        } else {
            rename_entry(fs, &slot, dest);      /* no such entry: rename */
        }
        return;
    }
    if (!(target.DIR_Attr & ATTR_DIRECTORY)) {
        printf("Error: %s is a file\n", dest);
        return;
    }
    move_entry(fs, &slot, entry_cluster(&target), dest);
}
