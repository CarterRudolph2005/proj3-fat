# FAT32 File System Utility

COP 4610, Project 3, Group 33. 

## Group Members
- **Carter Rudolph**: cgr24c@fsu.edu
- **Willa Gutowski**: wgg22@fsu.edu
- **Terryon lLarkins**: tl17@fsu.edu
## Division of Labor

### Part 1: Mounting the Image
- **Responsibilities**: Mount image, shell loop, `info` and `exit`
- **Assigned to**: Carter Rudolph

### Part 2: Navigation
- **Responsibilities**: Directory navigation with `cd` and `ls`
- **Assigned to**: Carter Rudolph

### Part 3: Create
- **Responsibilities**: `mkdir`, `creat`, FAT allocation and directory entries
- **Assigned to**: Terryon Larkins

### Part 4: Read
- **Responsibilities**: `open`, `close`, `lsof`, `lseek`, `read` and open-file table
- **Assigned to**: Terryon Larkins

### Part 5: Update
- **Responsibilities**: `write` (offset-based overwrite/extend, cluster allocation), `mv`
  and `rename`
- **Assigned to**: Willa Gutowski

### Part 6: Delete
- **Responsibilities**: `rm` and `rmdir` (cluster-chain deallocation, entry deletion)
- **Assigned to**: Willa Gutowski

### Extra Credit
- **Responsibilities**: `dump` (hex dump of a file) and `rm -r` (recursive delete)
- **Assigned to**: Willa Gutowski

## File Listing
```
proj3-fat/
│
├── src/
│ ├── main.c          # shell loop, prompt, command dispatch
│ ├── lexer.c         # input reading and tokenizing (starter code)
│ ├── fat32.c         # mount, FAT/cluster math, directory iteration, name helpers
│ ├── commands.c      # info, exit, cd, ls
│ ├── create.c        # mkdir, creat, FAT allocation
│ ├── read.c          # open-file table, seek and read
│ ├── update.c        # write, mv, rename
│ ├── delete.c        # rm, rmdir, cluster-chain freeing, entry removal
│ └── extra.c         # extra credit: dump, rm -r
│
├── include/
│ ├── lexer.h
│ ├── fat32.h         # on-disk structs (BootSector, DirEntry) and shared helpers
│ └── commands.h
│
├── tests/
│ ├── test_part1.sh   # mount, info, exit
│ ├── test_part2.sh   # cd, ls
│ ├── test_part5.sh   # write, mv, rename (+ integration sequence)
│ ├── test_part6.sh   # rm, rmdir
│ ├── test_extra.sh   # dump (checked against hexdump -C), rm -r
│ └── lib_fat.sh      # od/dd helpers the Part 5/6/extra tests use to inspect the image
│
├── README.md
└── Makefile
```
## How to Compile & Execute

### Requirements
- **Compiler**: `gcc` (C99)
- **Dependencies**: None

### Compilation
```bash
make
```
This will build the executable in `bin/filesys` (object files go in `obj/`).
### Execution
```bash
./bin/filesys fat32.img
```
This will run the program as a shell on the given FAT32 image, with the prompt `fat32.img/>`. The image path is required, so `make run` (which passes no arguments) only prints the usage message.

To run the tests (they work on a temporary copy, so the original image is not modified):

```bash
sh tests/test_part1.sh ../fat32_clean.img
sh tests/test_part2.sh ../fat32_clean.img
sh tests/test_part5.sh ../fat32_clean.img
sh tests/test_part6.sh ../fat32_clean.img
sh tests/test_extra.sh ../fat32_clean.img
```

## Bugs

## Extra Credit
- **Extra Credit 1**: `dump FILENAME` prints the file in `hexdump -C` layout (offset, 16 hex bytes, ASCII column). The file does not need to be open.
- **Extra Credit 2**: `rm -r DIRNAME` deletes a directory and everything under it.

## Considerations
Carter - Wrote helper functions & structs for traversing directories; used AI to generate tests and check + improve code.
Willa - Used AI to help me understand and apply the given powerpoints and to assist with code generation
Terryon - Used AI to assist with code generation. Also, used AI to help understand code for the upcoming exam
