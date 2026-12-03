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

#endif  // COMMANDS_H_
