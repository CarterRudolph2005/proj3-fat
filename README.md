# FAT32 File System Utility

COP 4610, Project 3, Group 33. 

## Group Members
- **Carter Rudolph**: cgr24c@fsu.edu
- **Jane Smith**: js19@fsu.edu
- **Alex Brown**: ab19@fsu.edu
## Division of Labor

### Part 1: Mounting the Image
- **Responsibilities**: Mount image, shell loop, `info` and `exit`
- **Assigned to**: Carter Rudolph

### Part 2: Navigation
- **Responsibilities**: Directory navigation with `cd` and `ls`
- **Assigned to**: Carter Rudolph

### Part 3: Create
- **Responsibilities**: `mkdir`, `creat`, FAT allocation and directory entries
- **Assigned to**: Alex Brown

### Part 4: Read
- **Responsibilities**: `open`, `close`, `lsof`, `lseek`, `read` and open-file table
- **Assigned to**: Alex Brown, Jane Smith

### Part 5: Update
- **Responsibilities**: [Description]
- **Assigned to**: Alex Brown, Jane Smith

### Part 6: Delete
- **Responsibilities**: [Description]
- **Assigned to**: Jane Smith

### Extra Credit
- **Responsibilities**: [Description]
- **Assigned to**: Alex Brown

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
│ └── read.c          # open-file table, seek and read
│
├── include/
│ ├── lexer.h
│ ├── fat32.h         # on-disk structs (BootSector, DirEntry) and shared helpers
│ └── commands.h
│
├── tests/
│ ├── test_part1.sh   # mount, info, exit
│ └── test_part2.sh   # cd, ls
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
```

## Bugs

## Extra Credit
- **Extra Credit 1**: [Extra Credit Option]
- **Extra Credit 2**: [Extra Credit Option]
- **Extra Credit 3**: [Extra Credit Option]

## Considerations
Carter - Wrote helper functions & structs for traversing directories; used AI to generate tests and check + improve code.
