#include <stdio.h>
#include <errno.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define local_chdir _chdir
#define local_getcwd _getcwd
#else
#include <unistd.h>
#define local_chdir chdir
#define local_getcwd getcwd
#endif
#include "cmds.h"
#include "app_printf.h"
#include "gu_path.h"

int cmd_lcd(int argc, char **argv)
{
    gu_path_t p;
    if (argc != 2 || gu_path_parse(argv[1], &p) != 0) {
        fprintf(stderr, "usage: lcd <local-directory>\n");
        return 2;
    }
    if (local_chdir(p.path) != 0) {
        fprintf(stderr, "lcd: %s: %s\n", p.path, strerror(errno));
        return 1;
    }
    return 0;
}

int cmd_lpwd(int argc, char **argv)
{
    char path[4096];
    (void)argv;
    if (argc != 1) {
        fprintf(stderr, "usage: lpwd\n");
        return 2;
    }
    if (!local_getcwd(path, sizeof path)) {
        perror("lpwd");
        return 1;
    }
    app_printf("%s\n", path);
    return 0;
}
