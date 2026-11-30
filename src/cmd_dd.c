/* dd: bounded raw transfers using the existing virtual block layer. */
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define seek64 _fseeki64
#define tell64 _ftelli64
#else
#include <unistd.h>
#define seek64 fseeko
#define tell64 ftello
#endif
#include "gu_path.h"
#include "vblk.h"
#include "vfs.h"
#include "diskio.h"
#include "app_printf.h"

static int number(const char *s, uint64_t *n)
{
    char *end;
    if (*s < '0' || *s > '9') return 0;
    errno = 0;
    *n = strtoull(s, &end, 10);
    return !errno && !*end;
}

/* Compare actual host file identities, including hard links. */
static int same_file(const char *a, const char *b)
{
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION x, y;
    HANDLE h = CreateFileA(a, 0, 7, NULL, OPEN_EXISTING, 0, NULL);
    HANDLE k = CreateFileA(b, 0, 7, NULL, OPEN_EXISTING, 0, NULL);
    int same = h != INVALID_HANDLE_VALUE && k != INVALID_HANDLE_VALUE &&
        GetFileInformationByHandle(h, &x) && GetFileInformationByHandle(k, &y) &&
        x.dwVolumeSerialNumber == y.dwVolumeSerialNumber &&
        x.nFileIndexHigh == y.nFileIndexHigh && x.nFileIndexLow == y.nFileIndexLow;
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (k != INVALID_HANDLE_VALUE) CloseHandle(k);
    return same;
#else
    struct stat x, y;
    return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

static const char *backing(vblk_t *v)
{
    return diskio_resolve(v->dev[0] ? v->dev : v->name);
}

int cmd_dd(int argc, char **argv)
{
    gu_path_t in, out;
    const char *is = NULL, *os = NULL, *ip = NULL, *op = NULL;
    uint64_t bs = 0, ib = 512, ob = 512, count = UINT64_MAX, skip = 0, seek = 0;
    uint64_t size, start, dest, n, total, done = 0, full = 0, partial = 0;
    int sync = 0, notrunc = 0, quiet = 0, zero, rc = 1;
    FILE *fi = NULL, *fo = NULL;
    vblk_t *vi = NULL, *vo = NULL;
    unsigned char *buf = NULL;
    for (int i = 1; i < argc; ++i) {
        char *a = argv[i], *v = strchr(a, '=');
        if (!v) goto bad;
        size_t k = (size_t)(v++ - a);
#define KEY(s) (k == sizeof(s)-1 && !memcmp(a,s,k))
        if (KEY("if") && !is) is = v;
        else if (KEY("of") && !os) os = v;
        else if (KEY("bs") && number(v,&bs) && bs) {}
        else if (KEY("ibs") && number(v,&ib) && ib) {}
        else if (KEY("obs") && number(v,&ob) && ob) {}
        else if (KEY("count") && number(v,&count)) {}
        else if (KEY("skip") && number(v,&skip)) {}
        else if (KEY("seek") && number(v,&seek)) {}
        else if (KEY("status") && !strcmp(v,"none")) quiet = 1;
        else if (KEY("conv")) {
            if (!strcmp(v,"sync")) sync = 1;
            else if (!strcmp(v,"notrunc")) notrunc = 1;
            else if (!strcmp(v,"sync,notrunc") || !strcmp(v,"notrunc,sync")) sync = notrunc = 1;
            else goto bad;
        } else goto bad;
#undef KEY
    }
    if (bs) ib = ob = bs;
    if (!is || !os || gu_path_parse(is,&in) || gu_path_parse(os,&out) ||
        ib > 16777216 || ob > 16777216 || skip > UINT64_MAX/ib || seek > UINT64_MAX/ob) goto bad;
    start = skip*ib; dest = seek*ob;
    zero = in.space == GU_PATH_VFS && !strcmp(in.path,"/dev/zero");
    if (zero) {
        if (count == UINT64_MAX || count > UINT64_MAX/ib) goto bad;
        size = count*ib; start = 0;
    } else if (in.space == GU_PATH_LOCAL) {
        struct stat st;
        ip = in.path;
        if (stat(ip,&st) || !S_ISREG(st.st_mode)) goto fail;
        fi = fopen(ip,"rb");
        if (!fi || seek64(fi,0,SEEK_END)) goto fail;
        int64_t len = tell64(fi);
        if (len < 0) goto fail;
        size = (uint64_t)len;
    } else {
        vi = vblk_open(in.path);
        if (!vi || !(ip = backing(vi))) goto fail;
        size = vblk_size_bytes(vi);
    }
    n = start < size ? size-start : 0;
    if (count <= UINT64_MAX/ib && n > count*ib) n = count*ib;
    total = n;
    if (sync && n%ib) {
        if (n > UINT64_MAX-(ib-n%ib)) goto bad;
        total += ib-n%ib;
    }
    if (dest > INT64_MAX || total > INT64_MAX-dest) goto bad;
    if (out.space == GU_PATH_LOCAL) {
        struct stat st;
        op = out.path;
        if (!stat(op,&st) && !S_ISREG(st.st_mode)) goto fail;
    } else {
        vo = vblk_open(out.path);
        if (!vo || vo->ro || !(op = backing(vo))) goto fail;
        size = vblk_size_bytes(vo);
        if (dest > size || total > size-dest) goto fail;
    }
    if (ip && (!strcmp(ip,op) || same_file(ip,op))) goto fail;
    /* Never overwrite any attached backing image through a host path,
       or any device sharing a backing image with a mounted filesystem. */
    for (int i = 0; i < g_vblk_count; ++i) {
        if (!g_vblk[i].name[0]) continue;
        const char *p = backing(&g_vblk[i]);
        if (!p || (strcmp(p,op) && !same_file(p,op))) continue;
        if (!vo) goto fail;
        for (int j = 0; j < vfs_mount_count(); ++j) {
            const vfs_mount_t *m = vfs_mount_get(j);
            if (m && (!strcmp(m->src,g_vblk[i].dev) || !strcmp(m->src,g_vblk[i].name))) goto fail;
        }
    }
    buf = malloc((size_t)ib);
    if (!buf) goto fail;
    if (fi && n && (start > INT64_MAX || seek64(fi,(int64_t)start,SEEK_SET))) goto fail;
    if (!vo) {
        /* Preserve prefix on seek; truncate tail after transfer. */
        fo = (notrunc || dest) ? fopen(op,"r+b") : fopen(op,"wb");
        if (!fo && errno == ENOENT) fo = fopen(op,"wb");
        if (!fo || seek64(fo,(int64_t)dest,SEEK_SET)) goto fail;
    }
    while (n) {
        uint32_t got = (uint32_t)(n < ib ? n : ib);
        uint32_t put = sync ? (uint32_t)ib : got;
        if (zero) memset(buf,0,got);
        else if (fi) { if (fread(buf,1,got,fi) != got) goto fail; }
        else if (!vblk_read_bytes(vi,start,got,buf)) goto fail;
        if (put > got) memset(buf+got,0,put-got);
        if (fo) { if (fwrite(buf,1,put,fo) != put) goto fail; }
        else if (!vblk_write_bytes(vo,dest+done,put,buf)) goto fail;
        if (got == ib) ++full; else ++partial;
        start += got; n -= got; done += put;
    }
    if (fo && fflush(fo)) goto fail;
    if (fo && !notrunc && dest) {
#ifdef _WIN32
        if (_chsize_s(_fileno(fo),dest+done)) goto fail;
#else
        if (ftruncate(fileno(fo),dest+done)) goto fail;
#endif
    }
    if (vo && !vblk_flush(vo)) goto fail;
    rc = 0;
    goto end;
bad:
    fprintf(stderr,"dd: invalid operands (explicit if/of required; block sizes 1..16777216)\n");
    goto end;
fail:
    fprintf(stderr,"dd: transfer rejected or I/O failed\n");
end:
    if (fi) fclose(fi);
    if (fo && fclose(fo)) rc = 1;
    free(buf);
    if (!rc && !quiet) app_printf("%" PRIu64 "+%" PRIu64 " records in\n%" PRIu64 "+%d records out\n%" PRIu64 " bytes copied\n",full,partial,done/ob,(int)(done%ob != 0),done);
    return rc;
}
