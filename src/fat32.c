#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "fat32.h"


int fs_mount(FileSystem *fs, const char *path) {
    memset(fs, 0, sizeof(*fs));
    fs->img = fopen(path, "r+b");
    if (fs->img == NULL) {
        perror("Failed to open image file");
        return -1;
    }

    if (fread(&fs->bpb, sizeof(BootSector), 1, fs->img) != 1) {
        fprintf(stderr, "Failed to read boot sector\n");
        fclose(fs->img);
        fs->img = NULL;
        return -1;
    }

    /* reject anything that isn't a sane FAT32 boot sector before we use it */
    uint8_t sig[2];
    if (fseek(fs->img, 510, SEEK_SET) != 0 ||
        fread(sig, 1, 2, fs->img) != 2 ||
        sig[0] != 0x55 || sig[1] != 0xAA ||
        fs->bpb.BPB_BytsPerSec == 0 || fs->bpb.BPB_SecPerClus == 0 ||
        fs->bpb.BPB_NumFATs == 0 || fs->bpb.BPB_FATSz32 == 0 ||
        fs->bpb.BPB_RootClus < 2) {
        fprintf(stderr, "Not a valid FAT32 image: %s\n", path);
        fclose(fs->img);
        fs->img = NULL;
        return -1;
    }

    fs->first_data_sector = fs->bpb.BPB_RsvdSecCnt + (fs->bpb.BPB_NumFATs * fs->bpb.BPB_FATSz32);

    fs->cwd_cluster = fs->bpb.BPB_RootClus;
    fs->cwd_path[0] = '\0';
    
    strncpy(fs->image_name, 
            (strrchr(path, '/') ? strrchr(path, '/') + 1 : path), 
            sizeof(fs->image_name) - 1);  
    fs->image_name[sizeof(fs->image_name) - 1] = '\0';

    return 0;
}

void fs_unmount(FileSystem *fs) {
    if (fs->img) {
        fclose(fs->img);
        fs->img = NULL;
    }
}

uint32_t bytes_per_cluster(FileSystem *fs) {
    return (uint32_t)fs->bpb.BPB_BytsPerSec * fs->bpb.BPB_SecPerClus;
}

long cluster_offset(FileSystem *fs, uint32_t cluster) {
    long sector = fs->first_data_sector + (long)(cluster - 2) * fs->bpb.BPB_SecPerClus;
    return sector * fs->bpb.BPB_BytsPerSec;
}

uint32_t fat_next_cluster(FileSystem *fs, uint32_t cluster) {
    long fat_offset = (long)fs->bpb.BPB_RsvdSecCnt * fs->bpb.BPB_BytsPerSec
                      + (long)cluster * 4;
    uint32_t next_cluster;

    if (fseek(fs->img, fat_offset, SEEK_SET) != 0 ||
        fread(&next_cluster, sizeof(next_cluster), 1, fs->img) != 1) {
        return FAT_EOC;     /* treat an unreadable entry as end of chain */
    }
    return next_cluster & FAT_MASK;
}

void dir_iter_begin(FileSystem *fs, DirectoryIterator *it, uint32_t dir_cluster) {
    /* a ".." entry pointing at the root stores cluster 0 */
    it->cluster = (dir_cluster == 0) ? fs->bpb.BPB_RootClus : dir_cluster;
    it->index = 0;
}

int dir_iter_next(FileSystem *fs, DirectoryIterator *it, DirEntry *entry, long *offset) {
    uint32_t entries_per_cluster = bytes_per_cluster(fs) / sizeof(DirEntry);

    if (it->index >= entries_per_cluster) {
        uint32_t next = fat_next_cluster(fs, it->cluster);
        if (next < 2 || next >= FAT_EOC) {
            return 0;       /* end of chain (or a free/reserved value) */
        }
        it->cluster = next;
        it->index = 0;
    }

    long pos = cluster_offset(fs, it->cluster) + (long)it->index * sizeof(DirEntry);
    if (fseek(fs->img, pos, SEEK_SET) != 0 ||
        fread(entry, sizeof(DirEntry), 1, fs->img) != 1) {
        return 0;
    }

    if (offset) {
        *offset = pos;
    }
    it->index++;
    return 1;
}

int name_to_fat(const char *name, uint8_t out[NAME_LEN]) {
    size_t len = strlen(name);

    if (len == 0 || len > NAME_LEN) {
        return -1;
    }
    /* "." and ".." are the only names allowed to contain a dot */
    int is_dot_entry = (strcmp(name, ".") == 0 || strcmp(name, "..") == 0);

    memset(out, ' ', NAME_LEN);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c <= ' ' || c == '/' || (c == '.' && !is_dot_entry)) {
            return -1;
        }
        out[i] = (uint8_t)toupper(c);
    }
    return 0;
}

void name_from_fat(const uint8_t raw[NAME_LEN], char *out) {
    int len = NAME_LEN;

    while (len > 0 && raw[len - 1] == ' ') {
        len--;
    }
    memcpy(out, raw, len);
    out[len] = '\0';
}

uint32_t entry_cluster(const DirEntry *entry) {
    return ((uint32_t)entry->DIR_FstClusHI << 16) | entry->DIR_FstClusLO;
}

int entry_is_visible(const DirEntry *entry) {
    return entry->DIR_Name[0] != DIR_END &&
           entry->DIR_Name[0] != DIR_DELETED &&
           entry->DIR_Attr != ATTR_LONG_NAME &&
           !(entry->DIR_Attr & ATTR_VOLUME_ID);
}

int dir_find(FileSystem *fs, uint32_t dir_cluster, const char *name,
             DirEntry *entry, long *offset) {
    uint8_t target[NAME_LEN];
    DirectoryIterator it;
    DirEntry e;
    long pos;

    if (name_to_fat(name, target) != 0) {
        return 0;
    }

    dir_iter_begin(fs, &it, dir_cluster);
    while (dir_iter_next(fs, &it, &e, &pos)) {
        if (e.DIR_Name[0] == DIR_END) {
            break;
        }
        if (!entry_is_visible(&e)) {
            continue;
        }
        if (memcmp(e.DIR_Name, target, NAME_LEN) == 0) {
            if (entry) {
                *entry = e;
            }
            if (offset) {
                *offset = pos;
            }
            return 1;
        }
    }
    return 0;
}
