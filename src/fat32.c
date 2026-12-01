#include <stdio.h>
#include <string.h>

#include "fat32.h"


int fs_mount(FileSystem *fs, const char *path) {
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
