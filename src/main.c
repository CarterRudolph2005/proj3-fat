#include <stdio.h>
#include <string.h>
#include <stdlib.h>


#include "lexer.h"
#include "fat32.h"
#include "commands.h"


int main(int argc, char *argv[])
{
	if (argc != 2) {
        fprintf(stderr, "Usage: %s <image_file>\n", argv[0]);
        return 1;
    }

    FileSystem fs;
    if (fs_mount(&fs, argv[1]) != 0) {
        return 1;
    }

    while (1) {
		printf("%s%s/> ", fs.image_name, fs.cwd_path);
        fflush(stdout); // to print the prompt immediately

		char *input = get_input();
        if (input[0] == '\0' && feof(stdin)) {
            free(input);
            fs_unmount(&fs);
            break;
        }

		tokenlist *tokens = get_tokens(input);
        if (tokens->size == 0) {
            free(input);
		    free_tokens(tokens);
            continue;
        }

		// dispatch_command(tokens);
        if (strcmp(tokens->items[0], "info") == 0) {
            if (tokens->size != 1) {
                printf("Usage: info\n");
            } else {
                cmd_info(&fs);
            }
        }
        else if (strcmp(tokens->items[0], "exit") == 0) {
            if (tokens->size != 1) {
                printf("Usage: exit\n");
            } else {
                cmd_exit(&fs);
                free(input);
                free_tokens(tokens);
                break;
            }
        }
        else if (strcmp(tokens->items[0], "cd") == 0) {
            if (tokens->size != 2) {
                printf("Usage: cd DIRNAME\n");
            } else {
                cmd_cd(&fs, tokens->items[1]);
            }
        }
        else if (strcmp(tokens->items[0], "ls") == 0) {
            if (tokens->size != 1) {
                printf("Usage: ls\n");
            } else {
                cmd_ls(&fs);
            }
        }
        else if (strcmp(tokens->items[0], "mkdir") == 0) {
            if (tokens->size != 2) {
                printf("Usage: mkdir DIRNAME\n");
            } else {
                cmd_mkdir(&fs, tokens->items[1]);
            }
        }
        else if (strcmp(tokens->items[0], "creat") == 0) {
            if (tokens->size != 2) {
                printf("Usage: creat FILENAME\n");
            } else {
                cmd_creat(&fs, tokens->items[1]);
            }
        }
        else if (strcmp(tokens->items[0], "open") == 0) {
            if (tokens->size != 3) {
                printf("Usage: open FILENAME FLAGS\n");
            } else {
                cmd_open(&fs, tokens->items[1], tokens->items[2]);
            }
        }
        else if (strcmp(tokens->items[0], "close") == 0) {
            if (tokens->size != 2) {
                printf("Usage: close FILENAME\n");
            } else {
                cmd_close(&fs, tokens->items[1]);
            }
        }
        else if (strcmp(tokens->items[0], "lsof") == 0) {
            if (tokens->size != 1) {
                printf("Usage: lsof\n");
            } else {
                cmd_lsof(&fs);
            }
        }
        else if (strcmp(tokens->items[0], "lseek") == 0) {
            if (tokens->size != 3) {
                printf("Usage: lseek FILENAME OFFSET\n");
            } else {
                cmd_lseek(&fs, tokens->items[1], tokens->items[2]);
            }
        }
        else if (strcmp(tokens->items[0], "read") == 0) {
            if (tokens->size != 3) {
                printf("Usage: read FILENAME SIZE\n");
            } else {
                cmd_read(&fs, tokens->items[1], tokens->items[2]);
            }
        }
        else {
            printf("Unknown command: %s\n", tokens->items[0]);
        }

		free(input);
		free_tokens(tokens);
	}

	return 0;
}
