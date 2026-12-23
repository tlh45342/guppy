#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
/* Independent minimal ISO 9660 writer. Level 1 directory tree. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#include <strings.h>
#define _stat64 stat
#define _S_IFREG S_IFREG
#define _stricmp strcasecmp
#endif
#include "app_printf.h"
#include "gu_path.h"
#include "vfs.h"
#include "vfs_stat.h"
#undef st_mtime
#undef st_atime
#undef st_ctime
#define S 2048
#include <dirent.h>

static void le(unsigned char*p,uint32_t v,int n){for(int i=0;i<n;i++)p[i]=(unsigned char)(v>>(8*i));}
static void be(unsigned char*p,uint32_t v,int n){for(int i=0;i<n;i++)p[n-1-i]=(unsigned char)(v>>(8*i));}
static void both(unsigned char*p,uint32_t v,int n){le(p,v,n);be(p+n,v,n);}
static void field(unsigned char*p,int n,const char*s){memset(p,' ',n);memcpy(p,s,strlen(s));}
static void iso_time(unsigned char *p,int64_t stamp){
 time_t t=(time_t)stamp;struct tm *v=gmtime(&t);
 if(!v||v->tm_year<0||v->tm_year>255){p[0]=70;p[1]=1;p[2]=1;return;}
 p[0]=(unsigned char)v->tm_year;p[1]=(unsigned char)(v->tm_mon+1);p[2]=(unsigned char)v->tm_mday;
 p[3]=(unsigned char)v->tm_hour;p[4]=(unsigned char)v->tm_min;p[5]=(unsigned char)v->tm_sec;p[6]=0;
}
static int rec(unsigned char*p,uint32_t lba,uint32_t size,int dir,const unsigned char*name,int n,int64_t stamp){
 int len=33+n+(!(n&1));memset(p,0,len);p[0]=(unsigned char)len;both(p+2,lba,4);both(p+10,size,4);
 iso_time(p+18,stamp);p[25]=dir?2:0;both(p+28,1,2);p[32]=(unsigned char)n;memcpy(p+33,name,n);return len;
}
static int sector(FILE*f,unsigned char*b){if(fwrite(b,1,S,f)!=S)return -1;memset(b,0,S);return 0;}
static void desc(unsigned char*b,int type){b[0]=(unsigned char)type;memcpy(b+1,"CD001",5);b[6]=1;}
static int valid(const char*s){int a=0,e=0,d=0;for(;*s;s++){if(*s=='.'&&!d){d=1;continue;}if(!((*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='_'))return 0;if(d)e++;else a++;}return a>=1&&a<=8&&e<=3&&(!d||e);}
static const char *host_path(const char *p) {
#ifdef _WIN32
 if ((p[0]=='\\'||p[0]=='/') && isalpha((unsigned char)p[1]) && p[2]==':') return p+1;
#endif
 return p;
}

typedef struct node {
 char *path; char *target; char name[16]; char original[256]; int local,dir;
 uint64_t size;uint32_t lba,parent,number,jsize,jlba; unsigned char jname[128];size_t jlen; int64_t stamp,atime,ctime; int tf; uint32_t mode,uid,gid,nlink,ce;
} node;
typedef struct tree {node *v; size_t n,cap;int rr;} tree;
static int add(tree*t,const char*p,const char*n,int local,int dir,uint64_t size,uint32_t parent,int64_t stamp){
 if(size>UINT64_C(0xffffffff)*2048||t->n>=UINT32_MAX)return -1;
 if(t->n==t->cap){size_t c=t->cap?t->cap*2:64;node*q=realloc(t->v,c*sizeof *q);if(!q)return -1;t->v=q;t->cap=c;}
 node*x=&t->v[t->n];memset(x,0,sizeof *x);
 x->path=malloc(strlen(p)+1);if(!x->path)return -1;strcpy(x->path,p);
 x->stamp=stamp;x->local=local;x->dir=dir;x->size=size;x->parent=parent;
 snprintf(x->name,sizeof x->name,"%s%s",n,dir?"":";1");t->n++;return 0;
}
#ifdef _WIN32
static wchar_t *iso_wide(const char *p){
 int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,p,-1,NULL,0);
 if(!n)return NULL;
 wchar_t*w=malloc((size_t)n*sizeof *w);if(!w)return NULL;
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,p,-1,w,n)){free(w);return NULL;}return w;
}
static int iso_stat(const char*p,struct _stat64*st){wchar_t*w=iso_wide(p);if(!w)return -1;int r=_wstat64(w,st);free(w);return r;}
static FILE*iso_input(const char*p){wchar_t*w=iso_wide(p);if(!w)return NULL;FILE*f=_wfopen(w,L"rb");free(w);return f;}
#else
#define iso_stat _stat64
static FILE*iso_input(const char*p){return fopen(p,"rb");}
#endif
static int meta(const char*p,int local,int*d,uint64_t*z,int64_t*stamp){
 if(local){
#ifdef _WIN32
 wchar_t*w=iso_wide(p);if(!w)return -1;DWORD attrs=GetFileAttributesW(w);free(w);
 if(attrs==INVALID_FILE_ATTRIBUTES||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))return -1;
#else
 struct stat linkst;if(lstat(p,&linkst)||S_ISLNK(linkst.st_mode))return -1;
#endif
 struct _stat64 st;if(iso_stat(p,&st))return -1;*d=S_ISDIR(st.st_mode);if(!*d&&!S_ISREG(st.st_mode))return -1;*z=st.st_size;
#ifdef _WIN32
 *stamp=st.st_mtime;
#elif defined(__APPLE__)
 *stamp=st.st_mtimespec.tv_sec;
#else
 *stamp=st.st_mtim.tv_sec;
#endif
 }
 else{struct g_stat st;if(vfs_stat(p,&st))return -1;*d=VFS_S_ISDIR(st.st_mode);if(!*d&&!VFS_S_ISREG(st.st_mode))return -1;*z=st.st_size;*stamp=st.st_mtim.tv_sec;}return 0;
}
static int link_target(const char*p,int local,char*b,size_t n){
 if(!local)return vfs_readlink(p,b,n);
#ifndef _WIN32
 return (int)readlink(p,b,n-1);
#else
 return -1;
#endif
}
static int source_meta(const char*p,int local,int rr,int*d,uint64_t*z,int64_t*stamp,char*target){
 int n=link_target(p,local,target,1024);
 if(n>=0){if(!rr||!n||n>=1023)return -1;target[n]=0;*d=0;*z=0;*stamp=1767225600;return 0;}
 target[0]=0;return meta(p,local,d,z,stamp);
}
static int save_target(node*x,const char*t){
 if(!*t)return 0;
 x->target=malloc(strlen(t)+1);if(!x->target)return -1;strcpy(x->target,t);return 0;
}
static int child(tree*t,uint32_t parent,const char*n){
 if(!strcmp(n,".")||!strcmp(n,".."))return 0;
 char name[16];size_t len=strlen(n);if(len>(t->rr?255:15))return -1;
 if(t->rr)name[0]=0;else{
 for(size_t i=0;i<=len;i++)name[i]=(char)toupper((unsigned char)n[i]);
 if(!valid(name))return -1;}
 node*x=&t->v[parent];size_t k=strlen(x->path);char*p=malloc(k+len+2);if(!p)return -1;
 sprintf(p,"%s/%s",x->path,n);int local=x->local,d;uint64_t z;int64_t stamp;
 char target[1024];int rc=source_meta(p,local,t->rr,&d,&z,&stamp,target);
 if(!rc && !t->rr && d && (strlen(name)>8||strchr(name,'.')))rc=-1;
 if(!rc && !t->rr){char id[16];snprintf(id,sizeof id,"%s%s",name,d?"":";1");for(size_t i=1;i<t->n;i++)if(t->v[i].parent==parent&&!strcmp(t->v[i].name,id))rc=-1;}
 if(!rc){rc=add(t,p,name,local,d,d?0:z,parent,stamp);if(!rc&&t->rr){strcpy(t->v[t->n-1].original,n);rc=save_target(&t->v[t->n-1],target);}}
 free(p);return rc;
}
static int scan(tree*t,uint32_t i){
 char*p=t->v[i].path;int rc=0;
 if(t->v[i].local){
#ifdef _WIN32
 size_t len=strlen(p);char*pattern=malloc(len+3);if(!pattern)return -1;sprintf(pattern,"%s/*",p);
 wchar_t*w=iso_wide(pattern);free(pattern);if(!w)return -1;
 WIN32_FIND_DATAW e;HANDLE h=FindFirstFileW(w,&e);free(w);
 if(h==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND?0:-1;
 do{char name[1024];if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,e.cFileName,-1,name,sizeof name,NULL,NULL)||child(t,i,name)){rc=-1;break;}}while(FindNextFileW(h,&e));
 if(!rc&&GetLastError()!=ERROR_NO_MORE_FILES)rc=-1;
 FindClose(h);
#else
 DIR*d=opendir(p);if(!d)return -1;struct dirent*e;errno=0;while((e=readdir(d))){if(child(t,i,e->d_name)){rc=-1;break;}errno=0;}if(errno)rc=-1;closedir(d);
#endif
 }
 else{struct file*f=NULL;if(vfs_open(p,VFS_O_RDONLY|VFS_O_DIRECTORY,0,&f))return -1;
 unsigned char b[4096];ssize_t n;
 while((n=vfs_getdents64(f,b,sizeof b))>0&&!rc){size_t off=0;while(off<(size_t)n){vfs_dirent64_t*e=(void*)(b+off);size_t h=offsetof(vfs_dirent64_t,d_name);if((size_t)n-off<=h||e->d_reclen<=h||e->d_reclen>(size_t)n-off||!memchr(e->d_name,0,e->d_reclen-h)||(!t->rr&&e->d_type==VFS_DT_LNK)||child(t,i,e->d_name)){rc=-1;break;}off+=e->d_reclen;}}
 if(n<0)rc=-1;
 vfs_close(f);}
 return rc;
}
static uint64_t blocks(uint64_t n){return (n+S-1)/S;}
static size_t rlen(size_t n){return 33+n+(!(n&1));}
static size_t rr_extra(int rr,int rootdot){return rr?(44+(rootdot?7+18:0)):0;}
static void rr_px(unsigned char*p,const node*x){
 memcpy(p,"PX",2);p[2]=44;p[3]=1;
 both(p+4,x->mode,4);both(p+12,x->nlink,4);both(p+20,x->uid,4);both(p+28,x->gid,4);both(p+36,0,4);
}
static size_t nm_size(size_t n){return n? n+5+(n>250?5:0):0;}
static size_t nm_write(unsigned char*p,const char*n){
 size_t left=strlen(n),total=0;
 while(left){size_t k=left>250?250:left;memcpy(p,"NM",2);p[2]=(unsigned char)(5+k);p[3]=1;p[4]=left>k?1:0;memcpy(p+5,n,k);p+=5+k;n+=k;left-=k;total+=5+k;}
 return total;
}
/* SL components, one record per component; continuation flags join records. */
static size_t sl_write(unsigned char*out,const char*t){
 if(!t)return 0;
 size_t pos=0;int root=*t=='/';
 if(root)t++;
 do{
 const char*e=t;while(*e&&*e!='/')e++;
 size_t n=(size_t)(e-t);unsigned flag=0;
 if(root){flag=8;n=0;root=0;e=t;}
 else if(n==1&&*t=='.'){flag=2;n=0;}
 else if(n==2&&t[0]=='.'&&t[1]=='.'){flag=4;n=0;}
 else if(!n){if(!*e)break;t=e+1;continue;}
 size_t left=n;const char*q=t;
 do{size_t k=left>248?248:left;int more=left>k||*e;
 if(out){unsigned char*p=out+pos;memcpy(p,"SL",2);p[2]=(unsigned char)(7+k);p[3]=1;p[4]=more?1:0;p[5]=(unsigned char)(flag|(left>k?1:0));p[6]=(unsigned char)k;memcpy(p+7,q,k);}
 pos+=7+k;q+=k;left-=k;}while(left);
 t=e;if(*t=='/')t++;
 }while(*t);
 if(out&&pos){size_t i=0;while(i+out[i+2]<pos)i+=out[i+2];out[i+4]=0;}
 return pos;
}
static size_t tf_size(const node*x){return x->tf==2?19:x->tf?26:0;}
static void tf_write(unsigned char*p,const node*x){
 if(!x->tf)return;
 memcpy(p,"TF",2);p[2]=(unsigned char)tf_size(x);p[3]=1;p[4]=x->tf==2?6:14;
 iso_time(p+5,x->stamp);iso_time(p+12,x->atime);if(x->tf==1)iso_time(p+19,x->ctime);
}
static size_t extra_size(const node*x){return nm_size(strlen(x->original))+sl_write(NULL,x->target);}
#define ISO_EXTENT_MAX UINT64_C(0xfffff800)
static uint64_t extent_count(const node*x){return x->dir||!x->size?1:(x->size+ISO_EXTENT_MAX-1)/ISO_EXTENT_MAX;}
static uint64_t record_space(uint64_t pos,size_t k,uint64_t count){while(count--){if(pos%S+k>S)pos=blocks(pos)*S;pos+=k;}return pos;}
static int emit_one(FILE*f,unsigned char*b,size_t*pos,const node*x,const unsigned char*n,size_t len,int rr,int rootdot){
 size_t nm=rr&&n[0]!=0&&n[0]!=1?strlen(x->original):0;
 size_t base=rlen(len),k=base+rr_extra(rr,rootdot)+tf_size(x)+(nm?(x->ce?28:extra_size(x)):0);
 if(k>255)return -1;
 if(*pos+k>S){if(sector(f,b))return -1;*pos=0;}
 unsigned char*p=b+*pos;
 rec(p,x->lba,x->size,x->dir,n,(int)len,x->stamp);
 if(rr){unsigned char*q=p+base;
 if(rootdot){memcpy(q,"SP\x07\x01\xbe\xef\x00",7);q+=7;
 memcpy(q,"ER",2);q[2]=18;q[3]=1;q[4]=10;q[5]=0;q[6]=0;q[7]=1;memcpy(q+8,"RRIP_1991A",10);q+=18;}
 rr_px(q,x);q+=44;tf_write(q,x);q+=tf_size(x);if(nm){if(x->ce){memcpy(q,"CE",2);q[2]=28;q[3]=1;both(q+4,x->ce,4);both(q+12,0,4);both(q+20,(uint32_t)extra_size(x),4);}else {size_t z=nm_write(q,x->original);sl_write(q+z,x->target);}}p[0]=(unsigned char)k;}
 *pos+=k;return 0;
}
static int emit(FILE*f,unsigned char*b,size_t*pos,const node*x,const unsigned char*n,size_t len,int rr,int rootdot){
 node part=*x;uint64_t left=x->size;
 do{part.size=left>ISO_EXTENT_MAX?ISO_EXTENT_MAX:left;if(emit_one(f,b,pos,&part,n,len,rr,rootdot))return -1;
 if(left>part.size){size_t k=rlen(len)+rr_extra(rr,rootdot)+tf_size(&part)+(rr&&n[0]!=0&&n[0]!=1&&strlen(part.original)?(part.ce?28:extra_size(&part)):0);b[*pos-k+25]|=128;}
 left-=part.size;part.lba+=(uint32_t)blocks(part.size);
 }while(left);return 0;
}
static int original_cmp(const void*a,const void*b){return strcmp(((const node*)a)->original,((const node*)b)->original);}
static int aliases(tree*t,size_t first){
 if(!t->rr)return 0;
 qsort(t->v+first,t->n-first,sizeof(node),original_cmp);
 for(size_t i=first;i<t->n;i++){
 if(i>first&&!strcmp(t->v[i-1].original,t->v[i].original))return -1;
 if(i>0xfffffff)return -1;
 snprintf(t->v[i].name,16,"%c%07X%s",t->v[i].dir?'D':'F',(unsigned)i,t->v[i].dir?"":";1");
 }
 return 0;
}
static int cmp(const void*a,const void*b){return strcmp(((const node*)a)->name,((const node*)b)->name);}
/* Joliet UCS-2BE, strict UTF-8 input, level 3 (64 code units). */
static int joliet_name(node*x){
 const unsigned char*p=(const unsigned char*)x->original;size_t n=0;
 while(*p){unsigned c=*p++;if(c>=0xc2&&c<=0xdf){if((*p&0xc0)!=0x80)return -1;c=((c&31)<<6)|(*p++&63);}
 else if(c>=0xe0&&c<=0xef){if((*p&0xc0)!=0x80)return -1;unsigned d=*p++;if((*p&0xc0)!=0x80)return -1;c=((c&15)<<12)|((d&63)<<6)|(*p++&63);if(c<0x800)return -1;}
 else if(c>=128)return -1;
 if(c<32||(c>=0xd800&&c<=0xdfff)||c>=0xfffe||c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|'||n>=128)return -1;
 be(x->jname+n,c,2);n+=2;}
 x->jlen=n;return n?0:-1;
}
static void jfield(unsigned char*p,size_t n,const char*s){for(size_t i=0;i<n;i+=2){p[i]=0;p[i+1]=*s?(unsigned char)*s++:32;}}
static int jemit_one(FILE*f,unsigned char*b,size_t*pos,const node*x,const unsigned char*n,size_t len){
 size_t k=rlen(len);if(*pos+k>S){if(sector(f,b))return -1;*pos=0;}
 rec(b+*pos,x->dir?x->jlba:x->lba,x->dir?x->jsize:x->size,x->dir,n,(int)len,x->stamp);*pos+=k;return 0;
}
static int jemit(FILE*f,unsigned char*b,size_t*pos,const node*x,const unsigned char*n,size_t len){
 node part=*x;uint64_t left=x->size;
 do{part.size=left>ISO_EXTENT_MAX?ISO_EXTENT_MAX:left;if(jemit_one(f,b,pos,&part,n,len))return -1;
 if(left>part.size)b[*pos-rlen(len)+25]|=128;
 left-=part.size;part.lba+=(uint32_t)blocks(part.size);
 }while(left);return 0;
}
int cmd_mkiso(int argc,char**argv){
 tree t={0};FILE*f=NULL;int rc=1,created=0;unsigned char b[S]={0},zero=0,one=1;
 if(argc<4||strcmp(argv[1],"-o")){fprintf(stderr,"usage: mkiso -o local:OUTPUT.iso [-V LABEL] [--timestamps] [-R] [-J] [--hybrid-efi] [-b PATH] [-eltorito-alt-boot] [-e PATH] [-c CATALOG] [-no-emul-boot] [-boot-load-size N] [-boot-load-seg N] DIRECTORY | FILE [FILE...]\n");return 2;}
 const char*label="MKISO_TEST";int first=3;int preserve=0,rr=0,efi=0,joliet=0,hybrid=0;const char*boot=NULL,*efipath=NULL;size_t efiidx=0;uint32_t eficount=0;size_t bootidx=0;size_t catidx=0;uint32_t catalog=0,loadsize=0,loadseg=0;const char*catname=NULL;
 if(first<argc&&!strcmp(argv[first],"-V")){
 if(first+2>=argc)return 2;
 label=argv[first+1];first+=2;
 size_t n=strlen(label);if(!n||n>32)return 2;
 for(size_t i=0;i<n;i++)if(!((label[i]>='A'&&label[i]<='Z')||(label[i]>='0'&&label[i]<='9')||label[i]=='_'||label[i]==' '))return 2;
 }
 if(first<argc&&!strcmp(argv[first],"--timestamps")){preserve=1;first++;}
 if(first<argc&&!strcmp(argv[first],"-R")){rr=1;first++;}
 while(first<argc){
 const char*o=argv[first];
 if(!strcmp(o,"--hybrid-efi")){if(hybrid)return 2;hybrid=1;first++;continue;}
 if(!strcmp(o,"-J")){joliet=1;rr=1;first++;continue;}
 if(!strcmp(o,"-eltorito-alt-boot")){first++;continue;}
 if(!strcmp(o,"-no-emul-boot")){first++;continue;}
 if(strcmp(o,"-e")&&strcmp(o,"-b")&&strcmp(o,"-c")&&strcmp(o,"-boot-load-size")&&strcmp(o,"-boot-load-seg"))break;
 if(first+2>=argc)return 2;
 const char*v=argv[first+1];first+=2;
 if(!strcmp(o,"-b")){if(boot)return 2;boot=v;}
 else if(!strcmp(o,"-e")){if(efipath)return 2;efipath=v;}
 else if(!strcmp(o,"-c")){if(catname)return 2;catname=v;}
 else{char*end;unsigned long n=strtoul(v,&end,0);if(!*v||*end||n>65535||*v=='-')return 2;
 if(!strcmp(o,"-boot-load-size")){if(!n)return 2;loadsize=(uint32_t)n;}else loadseg=(uint32_t)n;}
 }
 if(!boot&&efipath){boot=efipath;efipath=NULL;efi=1;}
 if(hybrid&&!efi&&!efipath)return 2;
 if(!boot&&(catname||loadsize||loadseg))return 2;
 if(efi&&(loadsize||loadseg))return 2;
 if(first>=argc)return 2;
 int explicit_local=!strncmp(argv[2],"local:",6);
 const char*out=host_path(argv[2]+(explicit_local?6:0));
 if(!*out||!strncmp(out,"/dev/",5)||!strncmp(out,"\\\\",2)||!strncmp(out,"//",2))return 2;
#ifdef _WIN32
 /* Reject DOS devices and alternate streams, even with extensions. */
 for(const char*q=out;*q;){
 const char*e=q;while(*e&&*e!='/'&&*e!='\\')e++;
 size_t n=(size_t)(e-q);char part[16]={0};size_t k=0;
 while(k<n&&k<15&&q[k]!='.'&&q[k]!=':'){part[k]=(char)toupper((unsigned char)q[k]);k++;}
 while(k&&part[k-1]==' ')part[--k]=0;
 if(!strcmp(part,"CON")||!strcmp(part,"PRN")||!strcmp(part,"AUX")||!strcmp(part,"NUL")||!strcmp(part,"CONIN$")||!strcmp(part,"CONOUT$")||((!strncmp(part,"COM",3)||!strncmp(part,"LPT",3))&&strlen(part)==4&&isdigit((unsigned char)part[3])))return 2;
 for(size_t j=0;j<n;j++)if(q[j]==':'&&!(q==out&&j==1&&isalpha((unsigned char)q[0])))return 2;
 q=*e?e+1:e;
 }
#endif
 t.rr=rr;
 if(add(&t,"","",1,1,0,0,0))goto done;
 for(int i=first;i<argc;i++){
 gu_path_t gp;if(gu_path_parse(argv[i],&gp))goto done;
 int local=gp.space==GU_PATH_LOCAL||!explicit_local,d;uint64_t z;int64_t stamp;
 const char*p=local?host_path(gp.path):gp.path;
 char target[1024];if(source_meta(p,local,rr,&d,&z,&stamp,target))goto done;
 if(d){if(argc!=first+1)goto done;free(t.v[0].path);t.v[0].path=malloc(strlen(p)+1);if(!t.v[0].path)goto done;strcpy(t.v[0].path,p);t.v[0].local=local;t.v[0].stamp=stamp;if(scan(&t,0))goto done;}
 else{const char*n=p;for(const char*q=p;*q;q++)if(*q=='/'||*q=='\\')n=q+1;char name[16];size_t len=strlen(n);if(len>(rr?255:15))goto done;
 if(rr){if(add(&t,p,"",local,0,z,0,stamp))goto done;strcpy(t.v[t.n-1].original,n);if(save_target(&t.v[t.n-1],target))goto done;}else{
 for(size_t j=0;j<=len;j++)name[j]=(char)toupper((unsigned char)n[j]);
 if(!valid(name)||add(&t,p,name,local,0,z,0,stamp))goto done;}}
 }
 if(catname){
 char name[16];size_t n=strlen(catname);
 if(!n||n> (rr?255:12)||strchr(catname,'/')||strchr(catname,'\\')||!strcmp(catname,".")||!strcmp(catname,".."))goto done;
 if(!rr){for(size_t j=0;j<=n;j++)name[j]=(char)toupper((unsigned char)catname[j]);if(!valid(name))goto done;}else name[0]=0;
 if(add(&t,"",name,1,0,S,0,1767225600))goto done;
 if(rr)strcpy(t.v[t.n-1].original,catname);
 }
 if(aliases(&t,1))goto done;
 qsort(t.v+1,t.n-1,sizeof(node),cmp);
 for(size_t i=2;i<t.n;i++)if(!strcmp(t.v[i-1].name,t.v[i].name))goto done;
 for(size_t i=1;i<t.n;i++)if(t.v[i].dir){size_t first=t.n;unsigned depth=1;for(uint32_t j=t.v[i].parent;j;j=t.v[j].parent)depth++;if(depth>=8||scan(&t,(uint32_t)i))goto done;if(aliases(&t,first))goto done;qsort(t.v+first,t.n-first,sizeof(node),cmp);}
 if(catname){for(size_t i=1;i<t.n;i++)if(!*t.v[i].path){catidx=i;break;}if(!catidx)goto done;}
 if(boot){
 for(size_t i=1;i<t.n;i++)if(i!=catidx&&!t.v[i].dir&&!t.v[i].target){
 char rel[4096];size_t pos=sizeof rel-1;rel[pos]=0;
 for(uint32_t j=(uint32_t)i;j;j=t.v[j].parent){
 const char*n=t.v[j].path;for(const char*q=n;*q;q++)if(*q=='/'||*q=='\\')n=q+1;
 size_t k=strlen(n);if(k+1>pos)goto done;pos-=k;memcpy(rel+pos,n,k);if(t.v[j].parent)rel[--pos]='/';
 }
 if(!strcmp(rel+pos,boot)){if(bootidx)goto done;bootidx=i;}
 if(efipath&&!strcmp(rel+pos,efipath)){if(efiidx)goto done;efiidx=i;}
 }
 if(!bootidx||!t.v[bootidx].size||t.v[bootidx].size>UINT32_MAX)goto done;
 if(efipath){if(!efiidx||efiidx==bootidx||!t.v[efiidx].size||t.v[efiidx].size%512||t.v[efiidx].size/512>65535)goto done;eficount=t.v[efiidx].size/512;}
 uint64_t sectors=((uint64_t)t.v[bootidx].size+511)/512;
 if(efi){if(t.v[bootidx].size%512||sectors>65535)goto done;loadsize=(uint32_t)sectors;}
 else{if(!loadsize){if(sectors>64)goto done;loadsize=(uint32_t)sectors;}
 if(loadsize>sectors||loadsize>64)goto done;}
 }
 if(!preserve)for(size_t i=0;i<t.n;i++)t.v[i].stamp=1767225600;
 if(rr)for(size_t i=0;i<t.n;i++){
 node*x=&t.v[i];x->mode=x->dir?0040755:0100644;x->nlink=x->dir?2:1;
 if(x->target){x->mode=0120777;}else if(*x->path){
 if(x->local){struct _stat64 st;if(iso_stat(x->path,&st))goto done;
 x->mode=(x->dir?0040000:0100000)|(st.st_mode&0777);
 if(preserve){
#ifdef _WIN32
 x->atime=st.st_atime;x->ctime=st.st_ctime;
#else
 #ifdef __APPLE__
 x->atime=st.st_atimespec.tv_sec;x->ctime=st.st_ctimespec.tv_sec;
#else
 x->atime=st.st_atim.tv_sec;x->ctime=st.st_ctim.tv_sec;
#endif
#endif
 x->tf=x->local?2:1;}
#ifndef _WIN32
 x->uid=st.st_uid;x->gid=st.st_gid;
#endif
 }else{struct g_stat st;if(vfs_stat(x->path,&st))goto done;x->mode=st.st_mode;x->uid=st.st_uid;x->gid=st.st_gid;if(preserve){x->atime=st.st_atim.tv_sec;x->ctime=st.st_ctim.tv_sec;x->tf=1;}}
 }
 if(x->dir)for(size_t j=1;j<t.n;j++)if(t.v[j].parent==i&&t.v[j].dir)x->nlink++;
 }
 uint32_t dirs=0;uint64_t pt=0;
 for(size_t i=0;i<t.n;i++)if(t.v[i].dir){if(++dirs>65535)goto done;t.v[i].number=dirs;size_t n=i?strlen(t.v[i].name):1;pt+=8+n+(n&1);}
 uint64_t jpt=0;uint32_t jpath=0;
 if(joliet){jpt=10;for(size_t i=1;i<t.n;i++){if(t.v[i].target||joliet_name(&t.v[i]))goto done;if(t.v[i].dir)jpt+=8+t.v[i].jlen;}}
 uint32_t pathbase=(boot?19:18)+joliet;
 uint64_t next=pathbase+2*blocks(pt);if(joliet){jpath=(uint32_t)next;next+=2*blocks(jpt);}if(boot)catalog=(uint32_t)next++;
 if(rr)for(size_t i=1;i<t.n;i++)if(rlen(strlen(t.v[i].name))+44+tf_size(&t.v[i])+extra_size(&t.v[i])>255)t.v[i].ce=1;
 for(size_t i=0;i<t.n;i++)if(t.v[i].dir){uint64_t pos=68+rr_extra(rr,i==0)+rr_extra(rr,0)+tf_size(&t.v[i])+tf_size(&t.v[t.v[i].parent]);for(size_t j=1;j<t.n;j++)if(t.v[j].parent==i){size_t k=rlen(strlen(t.v[j].name))+rr_extra(rr,0)+tf_size(&t.v[j])+(rr?(t.v[j].ce?28:extra_size(&t.v[j])):0);pos=record_space(pos,k,extent_count(&t.v[j]));}if(blocks(pos)*S>UINT32_MAX||next>UINT32_MAX)goto done;t.v[i].size=(uint32_t)(blocks(pos)*S);t.v[i].lba=(uint32_t)next;next+=blocks(pos);}
 if(joliet)for(size_t i=0;i<t.n;i++)if(t.v[i].dir){uint64_t pos=68;for(size_t j=1;j<t.n;j++)if(t.v[j].parent==i){size_t k=rlen(t.v[j].jlen);pos=record_space(pos,k,extent_count(&t.v[j]));}if(next>UINT32_MAX||blocks(pos)*S>UINT32_MAX)goto done;t.v[i].jlba=(uint32_t)next;t.v[i].jsize=(uint32_t)(blocks(pos)*S);next+=blocks(pos);}
 for(size_t i=1;i<t.n;i++)if(t.v[i].ce){if(extra_size(&t.v[i])>S)goto done;if(next>UINT32_MAX)goto done;t.v[i].ce=(uint32_t)next++;}
 for(size_t i=1;i<t.n;i++)if(i==catidx){t.v[i].lba=catalog;}else if(!t.v[i].dir){if(next>UINT32_MAX)goto done;t.v[i].lba=(uint32_t)next;next+=blocks(t.v[i].size);}
 if(next>UINT32_MAX||pt>UINT32_MAX)goto done;
 if(hybrid){node*x=&t.v[efi?bootidx:efiidx];if(next*4>UINT32_MAX||x->size%512||!x->size)goto done;
 /* MBR EFI system partition maps the existing FAT boot image. No BIOS disk bootstrap. */
 unsigned char*e=b+446;e[1]=0xfe;e[2]=0xff;e[3]=0xff;e[4]=0xef;e[5]=0xfe;e[6]=0xff;e[7]=0xff;le(e+8,x->lba*4,4);le(e+12,(uint32_t)(x->size/512),4);b[510]=0x55;b[511]=0xaa;}
 f=fopen(out,"wbx");if(!f)goto done;created=1;
 for(int i=0;i<16;i++)if(sector(f,b))goto done;
 desc(b,1);field(b+8,32,"MKISO");field(b+40,32,label);both(b+80,(uint32_t)next,4);both(b+120,1,2);both(b+124,1,2);both(b+128,S,2);both(b+132,(uint32_t)pt,4);le(b+140,pathbase,4);be(b+148,(uint32_t)(pathbase+blocks(pt)),4);rec(b+156,t.v[0].lba,t.v[0].size,1,&zero,1,t.v[0].stamp);
 field(b+190,128,"");field(b+318,128,"");field(b+446,128,"");field(b+574,128,"MKISO");field(b+702,37,"");field(b+739,37,"");field(b+776,37,"");for(int i=0;i<4;i++)memcpy(b+813+17*i,"0000000000000000",16);b[881]=1;
 if(sector(f,b))goto done;
 if(boot){desc(b,0);memcpy(b+7,"EL TORITO SPECIFICATION",23);le(b+71,catalog,4);if(sector(f,b))goto done;}
 if(joliet){desc(b,2);jfield(b+8,32,"MKISO");jfield(b+40,32,label);both(b+80,(uint32_t)next,4);memcpy(b+88,"%/E",3);both(b+120,1,2);both(b+124,1,2);both(b+128,S,2);both(b+132,(uint32_t)jpt,4);le(b+140,jpath,4);be(b+148,jpath+(uint32_t)blocks(jpt),4);rec(b+156,t.v[0].jlba,t.v[0].jsize,1,&zero,1,t.v[0].stamp);for(int i=190;i<=574;i+=128)jfield(b+i,128,"");for(int i=0;i<4;i++)memcpy(b+813+17*i,"0000000000000000",16);b[881]=1;if(sector(f,b))goto done;}
 desc(b,255);if(sector(f,b))goto done;
 for(int endian=0;endian<2;endian++){size_t pos=0;for(size_t i=0;i<t.n;i++)if(t.v[i].dir){unsigned char e[32]={0};size_t n=i?strlen(t.v[i].name):1;e[0]=(unsigned char)n;if(endian){be(e+2,t.v[i].lba,4);be(e+6,t.v[t.v[i].parent].number,2);}else{le(e+2,t.v[i].lba,4);le(e+6,t.v[t.v[i].parent].number,2);}if(i)memcpy(e+8,t.v[i].name,n);for(size_t j=0;j<8+n+(n&1);j++){b[pos++]=e[j];if(pos==S){if(sector(f,b))goto done;pos=0;}}}if(pos&&sector(f,b))goto done;}
 if(joliet)for(int endian=0;endian<2;endian++){size_t pos=0;for(size_t i=0;i<t.n;i++)if(t.v[i].dir){unsigned char e[136]={0};size_t n=i?t.v[i].jlen:1;e[0]=(unsigned char)n;if(endian){be(e+2,t.v[i].jlba,4);be(e+6,t.v[t.v[i].parent].number,2);}else{le(e+2,t.v[i].jlba,4);le(e+6,t.v[t.v[i].parent].number,2);}if(i)memcpy(e+8,t.v[i].jname,n);for(size_t j=0;j<8+n+(n&1);j++){b[pos++]=e[j];if(pos==S){if(sector(f,b))goto done;pos=0;}}}if(pos&&sector(f,b))goto done;}
 if(boot){
 b[0]=1;b[1]=efi?0xef:0;b[30]=0x55;b[31]=0xaa;memcpy(b+4,"GUPPY",5);
 unsigned sum=0;for(unsigned j=0;j<32;j+=2)sum+=b[j]+256u*b[j+1];le(b+28,(uint16_t)(0u-sum),2);
 b[32]=0x88;le(b+34,loadseg,2);le(b+38,loadsize,2);le(b+40,t.v[bootidx].lba,4);
 if(efiidx){b[64]=0x91;b[65]=0xef;le(b+66,1,2);b[96]=0x88;le(b+102,eficount,2);le(b+104,t.v[efiidx].lba,4);}
 if(sector(f,b))goto done;
 }
 for(size_t i=0;i<t.n;i++)if(t.v[i].dir){size_t pos=0;if(emit(f,b,&pos,&t.v[i],&zero,1,rr,i==0)||emit(f,b,&pos,&t.v[t.v[i].parent],&one,1,rr,0))goto done;for(size_t j=1;j<t.n;j++)if(t.v[j].parent==i&&emit(f,b,&pos,&t.v[j],(unsigned char*)t.v[j].name,strlen(t.v[j].name),rr,0))goto done;if(pos&&sector(f,b))goto done;}
 if(joliet)for(size_t i=0;i<t.n;i++)if(t.v[i].dir){size_t pos=0;if(jemit(f,b,&pos,&t.v[i],&zero,1)||jemit(f,b,&pos,&t.v[t.v[i].parent],&one,1))goto done;for(size_t j=1;j<t.n;j++)if(t.v[j].parent==i&&jemit(f,b,&pos,&t.v[j],t.v[j].jname,t.v[j].jlen))goto done;if(pos&&sector(f,b))goto done;}
 for(size_t i=1;i<t.n;i++)if(t.v[i].ce){size_t z=nm_write(b,t.v[i].original);sl_write(b+z,t.v[i].target);if(sector(f,b))goto done;}
 for(size_t i=1;i<t.n;i++)if(i!=catidx&&!t.v[i].dir&&!t.v[i].target){node*x=&t.v[i];FILE*in=NULL;struct file*vin=NULL;if(x->local){in=iso_input(x->path);if(!in)goto done;}else if(vfs_open(x->path,VFS_O_RDONLY,0,&vin))goto done;
 uint64_t left=x->size;int bad=0;while(left){size_t n=left>S?S:left;if((in?fread(b,1,n,in)!=n:vfs_read(vin,b,n)!=(ssize_t)n)||sector(f,b)){bad=1;break;}left-=(uint32_t)n;}if(in)fclose(in);if(vin)vfs_close(vin);if(bad)goto done;}
 if(fclose(f)){f=NULL;goto done;}f=NULL;rc=0;app_printf("ISO: %u sectors, %u directories, %u files\n",(unsigned)next,dirs,(unsigned)(t.n-dirs));
 done:if(f)fclose(f);if(rc&&created)remove(out);for(size_t i=0;i<t.n;i++){free(t.v[i].path);free(t.v[i].target);}free(t.v);if(rc)fprintf(stderr,"mkiso: failed (Level 1 names, maximum 8 directory levels)\n");return rc;
}
