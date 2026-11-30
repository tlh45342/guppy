#include <stdio.h>
#include "vfs.h"
int cmd_mv(int argc,char **argv) {
    if(argc!=3||vfs_rename(argv[1],argv[2])) { fprintf(stderr,"mv: cannot rename\n"); return 1; }
    return 0;
}
int cmd_rmdir(int argc,char **argv) {
    if(argc!=2||vfs_rmdir(argv[1])) { fprintf(stderr,"rmdir: cannot remove directory\n"); return 1; }
    return 0;
}
