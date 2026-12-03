#include <stdio.h>
#include <string.h>

#include "commands.h"

void cmd_info(FileSystem *fs) {
    printf("Position of Root Cluster: %u\n", 
        fs->bpb.BPB_RootClus);
    
    printf("Bytes per Sector: %u\n", 
        fs->bpb.BPB_BytsPerSec);
    
    printf("Sectors per Cluster: %u\n", 
        fs->bpb.BPB_SecPerClus);
    
    printf("Total Number of Clusters in Data Region: %u\n", 
        (fs->bpb.BPB_TotSec32 - fs->first_data_sector) / fs->bpb.BPB_SecPerClus);
    
    printf("Number of Entries in One FAT: %u\n",
        fs->bpb.BPB_FATSz32 * fs->bpb.BPB_BytsPerSec / 4);
    
    printf("Size of Image (in bytes): %u\n", 
        fs->bpb.BPB_TotSec32 * fs->bpb.BPB_BytsPerSec);
}

void cmd_exit(FileSystem *fs) {
    fs_unmount(fs);
}

void cmd_cd(FileSystem *fs, const char *name) {
    DirEntry e;

    if (strcmp(name, ".") == 0) {
        return;     /* root has no "." entry on disk, and it's a no-op anyway */
    }
    if (strcmp(name, "..") == 0 && fs->cwd_cluster == fs->bpb.BPB_RootClus) {
        printf("Error: already at the root directory\n");
        return;
    }
    if (!dir_find(fs, fs->cwd_cluster, name, &e, NULL)) {
        printf("Error: %s: no such directory\n", name);
        return;
    }
    if (!(e.DIR_Attr & ATTR_DIRECTORY)) {
        printf("Error: %s: not a directory\n", name);
        return;
    }

    if (strcmp(name, "..") == 0) {
        /* drop the last "/NAME"; at depth 1 this leaves "" (root) */
        char *slash = strrchr(fs->cwd_path, '/');
        if (slash) {
            *slash = '\0';
        }
    } else {
        /* show the on-disk name so "cd blue" displays as /BLUE */
        char shown[NAME_LEN + 1];
        name_from_fat(e.DIR_Name, shown);
        size_t used = strlen(fs->cwd_path);
        if (used + 1 + strlen(shown) >= sizeof(fs->cwd_path)) {
            printf("Error: path too long\n");
            return;
        }
        fs->cwd_path[used] = '/';
        strcpy(fs->cwd_path + used + 1, shown);
    }

    /* ".." to the root is stored on disk as cluster 0 */
    uint32_t target = entry_cluster(&e);
    fs->cwd_cluster = (target == 0) ? fs->bpb.BPB_RootClus : target;
}

void cmd_ls(FileSystem *fs) {
    DirectoryIterator it;
    DirEntry e;
    char name[NAME_LEN + 1];

    dir_iter_begin(fs, &it, fs->cwd_cluster);
    while (dir_iter_next(fs, &it, &e, NULL)) {
        if (e.DIR_Name[0] == DIR_END) {
            break;
        }
        if (!entry_is_visible(&e)) {
            continue;
        }
        name_from_fat(e.DIR_Name, name);
        printf("%s\n", name);
    }
}
