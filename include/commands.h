#ifndef COMMANDS_H_
#define COMMANDS_H_

#include "fat32.h"

void cmd_info(FileSystem *fs);
void cmd_exit(FileSystem *fs);
void cmd_cd(FileSystem *fs, const char *name);
void cmd_ls(FileSystem *fs);

void cmd_mkdir(FileSystem *fs, const char *name);
void cmd_creat(FileSystem *fs, const char *name);
void cmd_open(FileSystem *fs, const char *name, const char *mode);
void cmd_close(FileSystem *fs, const char *name);
void cmd_lsof(FileSystem *fs);
void cmd_lseek(FileSystem *fs, const char *name, const char *offset);
void cmd_read(FileSystem *fs, const char *name, const char *size);

// Part 5: update
/*
 * Splits a `write FILENAME "STRING"` line in place: *NAME and *TEXT point into
 * LINE. The quotes let STRING contain spaces. Returns 0 on bad syntax.
 */
int parse_write_args(char *line, char **name, char **text);
void cmd_write(FileSystem *fs, const char *name, const char *text);
void cmd_rename(FileSystem *fs, const char *name, const char *new_name);
/* mv NAME DEST: moves NAME into directory DEST, or renames it if DEST does
 * not exist. Errors if DEST is a file. */
void cmd_mv(FileSystem *fs, const char *name, const char *dest);

// Part 6: delete
void cmd_rm(FileSystem *fs, const char *name);
void cmd_rmdir(FileSystem *fs, const char *name);

// Extra credit
void cmd_dump(FileSystem *fs, const char *name);
void cmd_rm_recursive(FileSystem *fs, const char *name);

#endif  // COMMANDS_H_
