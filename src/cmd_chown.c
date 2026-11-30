#include <stdio.h>
#include <stdint.h>
#include "vfs.h"
static int number(const char **p,uint32_t *out)
{
    uint32_t n=0;
    if(**p<'0'||**p>'9') return -1;
    while(**p>='0'&&**p<='9') {
        unsigned d=(unsigned)(*(*p)++-'0');
        if(n>(UINT32_MAX-d)/10) return -1;
        n=n*10+d;
    }
    *out=n; return 0;
}
int cmd_chown(int argc,char **argv)
{
    uint32_t uid,gid;
    const char *p=argc==3?argv[1]:"";
    if(number(&p,&uid)||*p++!=':'||number(&p,&gid)||*p) {
        fprintf(stderr,"usage: chown <uid>:<gid> <path>\n"); return 1;
    }
    if(vfs_chown(argv[2],uid,gid)) {
        fprintf(stderr,"chown: cannot change ownership of '%s'\n",argv[2]); return 1;
    }
    return 0;
}
