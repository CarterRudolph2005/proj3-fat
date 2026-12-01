#include <stdio.h>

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
