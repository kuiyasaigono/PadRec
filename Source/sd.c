/* SPDX-License-Identifier: GPL-3.0-or-later
 * Only the worker touches FSA. Use the local SD volume when needed. Do
 * not unmount a shared volume, touch NAND, or shut down FSA in a game.
 */
#include "sd.h"
#include "plugin.h"
#include <coreinit/time.h>
#include <coreinit/filesystem_fsa.h>
#include <coreinit/debug.h>
#define DIR "/vol/external01/wiiu/PadRec"
#define PLUGINS "/vol/external01/wiiu/environments/aroma/plugins"
#define STATUS_PATH DIR "/STATUS.TXT"
#define STATUS_LIMIT (256u*1024u)
#define STATUS_LINE 256u
#define BLOCK 32768
static FSAClientHandle client=-1;
static FSAFileHandle file;
static unsigned char *bounce;
static char final[104],tmp[104],logpath[104];
static int opened,dir_ready;
static int fsa_ready;
static const char *reason;
const char *sd_problem(void) { return reason?reason:"PadRec: check SD"; }
static int fail(const char *msg) { reason=msg; return 0; }
static int prefix(const char *p,const char *lower) {
    while(*lower) {
        unsigned char b=(unsigned char)*p++;
        if(b>='A' && b<='Z') b+='a'-'A';
        if(b!=*lower++) return 0;
    }
    return 1;
}
/* A second line of defense for a manual install. Check the standard active
   directory, never move files from the console, and ignore .off backups. */
static int isolated(void) {
    FSADirectoryHandle d;
    if(FSAOpenDir(client,PLUGINS,&d)!=FS_ERROR_OK)
        return fail("PadRec: check Aroma plugins path");
    FSADirectoryEntry item;
    unsigned rec=0,link=0;
    FSError result;
    while((result=FSAReadDir(client,d,&item))==FS_ERROR_OK) {
        if(item.info.flags&FS_STAT_DIRECTORY) continue;
        unsigned len=0;
        while(len<sizeof item.name && item.name[len]) len++;
        if(len>=sizeof item.name || len<10 || !prefix(item.name+len-4,".wps")) continue;
        if(prefix(item.name,"padlink")) link++;
        if(prefix(item.name,"padrec")) rec++;
    }
    FSACloseDir(client,d);
    if(link) return fail("PadRec: move PadLink out of plugins");
    if(rec>1) return fail("PadRec: duplicate PadRec files");
    if(result!=FS_ERROR_END_OF_DIR) return fail("PadRec: cannot check plugins");
    return 1;
}

static char *put(char *p,const char *s) {
    while(*s) *p++=*s++;
    *p=0; return p;
}
static char *num(char *p,unsigned n,int digits) {
    for(int i=digits;i;){p[--i]='0'+n%10; n/=10;}
    return p+digits;
}
static void path(char *p,const OSCalendarTime *t,unsigned i,const char *ext) {
    p=put(p,DIR "/PadRec-");
    p=num(p,t->tm_year,4); p=num(p,t->tm_mon+1,2); p=num(p,t->tm_mday,2);
    *p++='-'; p=num(p,t->tm_hour,2); p=num(p,t->tm_min,2); p=num(p,t->tm_sec,2);
    *p++='-'; p=num(p,i,2); put(p,ext);
}
static int absent(const char *p) {
    FSAStat st;
    return FSAGetStat(client,p,&st)==FS_ERROR_NOT_FOUND;
}
int sd_room(void) {
    uint64_t free_bytes=0;
    FSError rc=FSAGetFreeSpaceSize(client,DIR,&free_bytes);
    /* Try the mount point if the driver cannot query a subdirectory.
       Never infer unlimited space from a failed or invalid measurement. */
    if(rc!=FS_ERROR_OK || free_bytes==UINT64_MAX)
        rc=FSAGetFreeSpaceSize(client,"/vol/external01",&free_bytes);
    if(rc!=FS_ERROR_OK || free_bytes==UINT64_MAX)
        return fail("PadRec: SD space unknown");
    /* Leave 64 MiB plus one full polling interval at the maximum rate,
       an index, a header and room for filesystem and diagnostic writes. */
    const uint64_t need=64ull*1024*1024+FPS*CHUNK_CAP+MAXINDEX+HEAD+128*1024;
    if(free_bytes<need) return fail("PadRec: low SD space");
    return 1;
}
/* A local mount belongs to this FSA client. Never forcibly unmount an
   already visible volume. Both recording and probes release the client. */
static int session(void) {
    final[0]=tmp[0]=logpath[0]=0;
    reason=0; dir_ready=0;
    if(!fsa_ready && FSAInit()!=FS_ERROR_OK) return fail("PadRec: FSA init failed");
    fsa_ready=1;
    client=FSAAddClient(0);
    if(client<=0) { client=-1; return fail("PadRec: no FSA client"); }
    FSAStat root;
    if(FSAGetStat(client,"/vol/external01/wiiu",&root)!=FS_ERROR_OK) {
        FSError m=FSAMount(client,"/dev/sdcard01","/vol/external01",FSA_MOUNT_FLAG_LOCAL_MOUNT,0,0);
        if((m!=FS_ERROR_OK && m!=FS_ERROR_ALREADY_EXISTS) ||
            FSAGetStat(client,"/vol/external01/wiiu",&root)!=FS_ERROR_OK)
            return fail("PadRec: SD mount failed");
    }
    FSError rc=FSAMakeDir(client,DIR,(FSMode)0x777);
    if(rc!=FS_ERROR_OK) {
        FSAStat st;
        if(FSAGetStat(client,DIR,&st)!=FS_ERROR_OK || !(st.flags&FS_STAT_DIRECTORY))
            return fail("PadRec: cannot make recording folder");
    }
    dir_ready=1;
    return 1;
}
/* A single bounded printable ASCII line. The worker calls this only
   between complete writes, so the aligned FSA bounce buffer is idle. */
const char *sd_status(const char *line) {
    if(!line || !*line) return "PadRec: empty status";
    if(client<0 || !dir_ready) return sd_problem();
    if(!bounce) {
        if(!MEMAllocFromMappedMemoryForGX2Ex || !MEMFreeToMappedMemory)
            return "PadRec: MemoryMapping missing";
        bounce=MEMAllocFromMappedMemoryForGX2Ex(STATUS_LINE,64);
        if(!bounce) return "PadRec: no status buffer";
    }
    OSCalendarTime t;
    OSTicksToCalendarTime(OSGetTime(),&t);
    char *base=(char *)bounce, *p=base;
    p=num(p,t.tm_year,4); *p++='-'; p=num(p,t.tm_mon+1,2); *p++='-';
    p=num(p,t.tm_mday,2); *p++=' '; p=num(p,t.tm_hour,2); *p++=':';
    p=num(p,t.tm_min,2); *p++=':'; p=num(p,t.tm_sec,2); *p++=' ';
    while(p<base+STATUS_LINE-2 && *line) {
        unsigned char c=(unsigned char)*line++;
        *p++=(c>=32 && c<=126)?(char)c:'?';
    }
    *p++='\r'; *p++='\n';
    unsigned n=(unsigned)(p-base);
    FSAStat st;
    FSError rc=FSAGetStat(client,STATUS_PATH,&st);
    if(rc==FS_ERROR_OK) {
        if(st.flags&FS_STAT_DIRECTORY) return "PadRec: STATUS.TXT is a folder";
        if(st.size>STATUS_LIMIT-n) return "PadRec: STATUS.TXT full";
    } else if(rc!=FS_ERROR_NOT_FOUND) return "PadRec: cannot check STATUS.TXT";
    FSAFileHandle status;
    if(FSAOpenFileEx(client,STATUS_PATH,"a",(FSMode)0x666,FS_OPEN_FLAG_NONE,0,&status)!=FS_ERROR_OK)
        return "PadRec: cannot append STATUS.TXT";
    int ok=(int)FSAWriteFile(client,bounce,1,n,status,0)==(int)n;
    if(ok) ok=FSAFlushFile(client,status)==FS_ERROR_OK;
    if(FSACloseFile(client,status)!=FS_ERROR_OK) ok=0;
    return ok?0:"PadRec: STATUS.TXT write failed";
}
static int release_session(void) {
    int ok=1;
    dir_ready=0;
    if(opened) { ok=FSACloseFile(client,file)==FS_ERROR_OK; opened=0; }
    if(client>=0) {
        if(FSADelClient(client)!=FS_ERROR_OK) ok=0;
        client=-1;
    }
    if(bounce) { MEMFreeToMappedMemory(bounce); bounce=0; }
    return ok;
}
const char *sd_probe(const char *line) {
    if(client>=0 || opened || bounce) return "PadRec: SD session busy";
    const char *error=session()?sd_status(line):sd_problem();
    if(!release_session() && !error) return "PadRec: SD cleanup failed";
    return error;
}
int sd_begin(void) {
    if(!session() || !isolated()) return 0;
    if(!sd_room()) return 0;
    bounce=MEMAllocFromMappedMemoryForGX2Ex(BLOCK,64);
    if(!bounce) return fail("PadRec: no SD buffer memory");
    return sd_next();
}
int sd_next(void) {
    if(opened || !dir_ready || !bounce) return fail("PadRec: SD session busy");
    final[0]=tmp[0]=logpath[0]=0;
    OSCalendarTime t;
    OSTicksToCalendarTime(OSGetTime(),&t);
    for(unsigned i=0;i<100;i++) {
        path(final,&t,i,".avi"); path(tmp,&t,i,".tmp"); path(logpath,&t,i,".log");
        if(absent(final) && absent(tmp) && absent(logpath)) return 1;
    }
    final[0]=tmp[0]=logpath[0]=0;
    return fail("PadRec: cannot reserve file name");
}
static int send(unsigned n) {
    return (int)FSAWriteFile(client,bounce,1,n,file,0)==(int)n;
}
int sd_put(unsigned char *data,unsigned n) {
    if(!opened || !n) return 0;
    while(n) {
        unsigned b=n>BLOCK?BLOCK:n;
        for(unsigned i=0;i<b;i++) bounce[i]=data[i];
        if(!send(b)) return 0;
        data+=b; n-=b;
    }
    return 1;
}
int sd_open(Avi *a) {
    if(opened || !tmp[0] || !absent(tmp) || FSAOpenFileEx(client,tmp,"w",(FSMode)0x666,FS_OPEN_FLAG_NONE,0,&file)!=FS_ERROR_OK) return 0;
    opened=1;
    avi_header(a,bounce);
    return send(HEAD);
}
int sd_commit(const Avi *a) {
    if(!opened || !a->frames) return 0;
    unsigned n=8+a->frames*(a->sound?32:16);
    int ok=sd_put(a->idx,n) && FSASetPosFile(client,file,0)==FS_ERROR_OK;
    if(ok) {
        avi_header(a,bounce);
        ok=send(HEAD) && FSAFlushFile(client,file)==FS_ERROR_OK;
    }
    if(FSACloseFile(client,file)!=FS_ERROR_OK) ok=0;
    opened=0;
    return ok && absent(final) && FSARename(client,tmp,final)==FS_ERROR_OK;
}
void sd_error(const char *s,const char *details) {
    if(!s || client<0 || !bounce || !logpath[0] || !absent(logpath)) return;
    FSAFileHandle log;
    if(FSAOpenFileEx(client,logpath,"w",(FSMode)0x666,FS_OPEN_FLAG_NONE,0,&log)!=FS_ERROR_OK) return;
    unsigned n=0;
    while(n<256 && s[n]) { bounce[n]=s[n]; n++; }
    bounce[n++]='\n';
    if(details) {
        while(n<510 && *details) bounce[n++]=(unsigned char)*details++;
        bounce[n++]='\n';
    }
    FSAWriteFile(client,bounce,1,n,log,0);
    FSACloseFile(client,log);
}
void sd_end(void) { release_session(); }
void sd_title_end(void) { fsa_ready=0; }

