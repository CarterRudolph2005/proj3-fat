#ifndef FAT32_H_
#define FAT32_H_


#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint8_t BS_jmpBoot[3];
    uint8_t BS_OEMName[8];
    uint16_t BPB_BytsPerSec;
    uint8_t BPB_SecPerClus;
    uint16_t BPB_RsvdSecCnt;
    uint8_t BPB_NumFATs;
    uint16_t BPB_RootEntCnt;
    uint16_t BPB_TotSec16;
    uint8_t BPB_Media;
    uint16_t BPB_FATSz16;
    uint16_t BPB_SecPerTrk;
    uint16_t BPB_NumHeads;
    uint32_t BPB_HiddSec;
    uint32_t BPB_TotSec32;
    uint32_t BPB_FATSz32;
    uint16_t BPB_ExtFlags;
    uint16_t BPB_FSVer;
    uint32_t BPB_RootClus;
    uint16_t BPB_FSInfo;
    uint16_t BPB_BkBootSec;
    uint8_t BPB_Reserved[12];
    uint8_t BS_DrvNum;
    uint8_t BS_Reserved1;
    uint8_t BS_BootSig;
    uint32_t BS_VolID;
    uint8_t BS_VolLab[11];
    uint8_t BS_FilSysType[8];
} __attribute__((packed)) BootSector;

#define MAX_OPEN_FILES 10

typedef struct {
    int used;
    long entry_offset;
    char name[12];
    char mode[4];
    uint32_t offset;
    char path[270];
} OpenFile;

typedef struct {
    FILE *img;
    BootSector bpb;
    uint32_t first_data_sector;
    char image_name[256];
    uint32_t cwd_cluster;
    char cwd_path[256];
    OpenFile open_files[MAX_OPEN_FILES];
} FileSystem;

typedef struct {
    uint8_t DIR_Name[11];
    uint8_t DIR_Attr;
    uint8_t DIR_NTRes;
    uint8_t DIR_CrtTimeTenth;
    uint16_t DIR_CrtTime;
    uint16_t DIR_CrtDate;
    uint16_t DIR_LstAccDate;
    uint16_t DIR_FstClusHI;
    uint16_t DIR_WrtTime;
    uint16_t DIR_WrtDate;
    uint16_t DIR_FstClusLO;
    uint32_t DIR_FileSize;
} __attribute__((packed)) DirEntry;

_Static_assert(sizeof(BootSector) == 90, "BootSector must be 90 bytes");
_Static_assert(sizeof(DirEntry) == 32, "DirEntry must be 32 bytes");

#define ATTR_LONG_NAME  0x0F        // long-filename piece = skip
#define ATTR_VOLUME_ID  0x08        // volume label, not a real file
#define ATTR_DIRECTORY  0x10
#define ATTR_ARCHIVE    0x20        // regular file, set when it is modified
#define DIR_END         0x00        // first name byte = no more entries
#define DIR_DELETED     0xE5        // first name byte = free slot
#define FAT_MASK        0x0FFFFFFF  // FAT32 entries use the low 28 bits
#define FAT_EOC         0x0FFFFFF8  // >= end of chain

/* Position inside a directory's cluster chain. */
typedef struct {
    uint32_t cluster;   /* cluster currently being read */
    uint32_t index;     /* entry number within that cluster */
} DirectoryIterator;

int fs_mount(FileSystem *fs, const char *path);
void fs_unmount(FileSystem *fs);

// Byte offset in the image where CLUSTER's data starts.
long cluster_offset(FileSystem *fs, uint32_t cluster);

// Next cluster in the chain, or FAT_EOC on end of chain or read error.
uint32_t fat_next_cluster(FileSystem *fs, uint32_t cluster);

// Starts iterating DIR_CLUSTER (0 means the root directory)
void dir_iter_begin(FileSystem *fs, DirectoryIterator *it, uint32_t dir_cluster);
/*
 * Fills ENTRY with the next slot and OFFSET (may be NULL) with its absolute
 * byte offset in the image. Returns every slot, including free (DIR_DELETED)
 * and end (DIR_END) ones; callers filter. Returns 0 when the chain ends.
 */
int dir_iter_next(FileSystem *fs, DirectoryIterator *it, DirEntry *entry, long *offset);

/*
 * Names follow the spec: no spaces, no extensions, at most 11 characters,
 * so the whole 11-byte DIR_Name field holds the name, uppercased and
 * space-padded ("blue" -> "BLUE       "). "." and ".." are allowed.
 */
#define NAME_LEN 11

// Converts NAME to on-disk form in OUT. Returns 0, or -1 if NAME is invalid.
int name_to_fat(const char *name, uint8_t out[NAME_LEN]);

// Converts an on-disk name to a printable string (trailing spaces removed).
// OUT must hold at least NAME_LEN + 1 bytes.
void name_from_fat(const uint8_t raw[NAME_LEN], char *out);

// First cluster of the file or directory ENTRY points to.
uint32_t entry_cluster(const DirEntry *entry);

// 1 if ENTRY is a real file/directory: not end, deleted, long-name or volume label.
// (Stop iterating at DIR_END yourself; this only says "skip it".)
int entry_is_visible(const DirEntry *entry);

/*
 * Looks up NAME in the directory starting at DIR_CLUSTER (0 = root).
 * Skips deleted, long-filename and volume-label entries.
 * Returns 1 if found (fills ENTRY and OFFSET if they're not NULL), else 0.
 */
int dir_find(FileSystem *fs, uint32_t dir_cluster, const char *name,
             DirEntry *entry, long *offset);

uint32_t bytes_per_cluster(FileSystem *fs);
uint32_t max_cluster(FileSystem *fs);
int image_write(FileSystem *fs, long pos, const void *data, size_t size);
int fat_set_cluster(FileSystem *fs, uint32_t cluster, uint32_t value);
uint32_t allocate_cluster(FileSystem *fs);
OpenFile *find_open_file(FileSystem *fs, long entry_offset);

/* Writes ENTRY into the first free slot of directory DIR (0 = root), adding a
 * cluster to DIR if it is full. Returns 1 on success. */
int dir_insert_entry(FileSystem *fs, uint32_t dir, const DirEntry *entry);

/*
 * Looks up regular file NAME in the cwd and its open-file table slot.
 * Prints an error and returns NULL if it is missing, a directory or not open.
 */
OpenFile *lookup_open(FileSystem *fs, const char *name, DirEntry *e);

/* ---- Parts 5 and 6 (update.c, delete.c) ---- */

#define MAX_LFN_ENTRIES 20  // a 255-char long name needs at most 20 entries

/* A short-name entry plus the long-name (LFN) entries stored just before it. */
typedef struct {
    DirEntry entry;
    long offset;                    /* image offset of the short entry */
    long lfn[MAX_LFN_ENTRIES];      /* image offsets of its LFN entries */
    int nlfn;
    DirectoryIterator after;        /* iterator positioned just past it */
} EntrySlot;

/* Like dir_find, but also records the entry's LFN entries. 1 if found. */
int dir_find_slot(FileSystem *fs, uint32_t dir_cluster, const char *name,
                  EntrySlot *slot);

/* Marks SLOT (and its LFN entries) free in its directory. 1 on success. */
int dir_remove_slot(FileSystem *fs, const EntrySlot *slot);

/* Sets every FAT entry in the chain starting at FIRST to free. 1 on success. */
int free_cluster_chain(FileSystem *fs, uint32_t first);

#endif /* FAT32_H_ */