#ifndef COMMANDS_H_
#define COMMANDS_H_

#include "fat32.h"

void cmd_info(FileSystem *fs);
void cmd_exit(FileSystem *fs);
void cmd_cd(FileSystem *fs, const char *name);
void cmd_ls(FileSystem *fs);

#endif  // COMMANDS_H_
