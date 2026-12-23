/* SPDX-License-Identifier: GPL-3.0-or-later
 * Deterministic fault points on the host's private test directory only.
 * Every scenario is a new process. The mock clock always reports the
 * same date, so the writer has to reserve a fresh name at every split.
 */
static const char *scenario;
static int parts;
static FILE *movie;
static void stop_at_split(void);
static int test_is(const char *s) { return !strcmp(scenario,s); }
static int FSAGetFreeSpaceSize(int c,const char *p,uint64_t *v) {
    *v=1000000000;
    if(test_is("low") || (test_is("running_low") && tick>=700)) *v=64u*1024*1024-1;
    if(test_is("split_low") && tick>=1500) *v=0;
    if(test_is("margin")) *v=65u*1024*1024;
    if(test_is("invalid")) *v=UINT64_MAX;
    if(test_is("fallback") && strcmp(p,"/vol/external01")) return FS_ERROR_UNAVAILABLE_COMMAND;
    if(test_is("unknown")) return FS_ERROR_UNSUPPORTED_COMMAND;
    if(test_is("running_unknown") && tick>=700) return FS_ERROR_UNAVAILABLE_COMMAND;
    return FS_ERROR_OK;
}
static int FSAOpenFileEx(int c,const char *s,const char *mode,int a,int b,int d,FILE **out) {
    int recording=strstr(s,".tmp")!=NULL;
    if(recording && ++parts==2 && test_is("open_fail")) return -1;
    if(strcmp(mode,"a")) {
        FSAStat st;
        assert(FSAGetStat(c,s,&st)==FS_ERROR_NOT_FOUND);
    }
    *out=fopen(namepart(s),!strcmp(mode,"a")?"ab":"wb");
    if(recording) movie=*out;
    return *out?0:-1;
}
static int FSAWriteFile(int c,void *p,int size,int n,FILE *f,unsigned flags) {
    if(f==movie && parts==2 && test_is("short_write") && ftell(f)>324 && n>1000)
        return (int)fwrite(p,size,n/2,f);
    return (int)fwrite(p,size,n,f);
}
static int FSAFlushFile(int c,FILE *f) {
    if(f==movie && parts==2 && test_is("flush_fail")) return -1;
    return fflush(f);
}
#undef FSACloseFile
static int FSACloseFile(int c,FILE *f) {
    if(f==movie) movie=NULL;
    return fclose(f);
}
static int FSARename(int c,const char *f,const char *t) {
    FSAStat st;
    assert(!movie && FSAGetStat(c,t,&st)==FS_ERROR_NOT_FOUND);
    if(parts==2 && test_is("rename_fail")) return -1;
    int rc=rename(namepart(f),namepart(t));
    if(parts==1 && test_is("stop")) stop_at_split();
    if(parts==1 && test_is("delay")) OSSleepTicks(180);
    if(parts==1 && test_is("stall")) OSSleepTicks(580);
    return rc;
}
