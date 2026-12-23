/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the same recording worker on its own host thread. */
#ifdef _WIN32
static HANDLE mock_thread;
static int (*entry)(int,void *);
static DWORD WINAPI invoke(LPVOID unused) { return (DWORD)entry(0,0); }
static int launch(int (*fn)(int,void *)) {
    assert(mock_thread==NULL);
    entry=fn;
    mock_thread=CreateThread(NULL,0,invoke,NULL,CREATE_SUSPENDED,NULL);
    return mock_thread!=NULL;
}
static void join_mock(void) {
    assert(mock_thread && WaitForSingleObject(mock_thread,5000)==WAIT_OBJECT_0);
    CloseHandle(mock_thread); mock_thread=NULL; joins++;
}
static OSTime stamp(void) {
    LARGE_INTEGER time,freq;
    QueryPerformanceCounter(&time); QueryPerformanceFrequency(&freq);
    return time.QuadPart*1000/freq.QuadPart;
}
#define OSResumeThread(t) ResumeThread(mock_thread)
#else
#include <pthread.h>
#include <time.h>
#include <errno.h>
static pthread_t thread_storage, *mock_thread;
static int (*entry)(int,void *);
static void *invoke(void *unused) { (void)unused; entry(0,0); return NULL; }
static int launch(int (*fn)(int,void *)) {
    assert(mock_thread==NULL);
    entry=fn;
    mock_thread=&thread_storage;
    return 1;
}
static void start_mock(void) {
    assert(mock_thread && pthread_create(mock_thread,NULL,invoke,NULL)==0);
}
static void join_mock(void) {
    assert(mock_thread && pthread_join(*mock_thread,NULL)==0);
    mock_thread=NULL; joins++;
}
static OSTime stamp(void) {
    struct timespec ts;
    assert(clock_gettime(CLOCK_MONOTONIC,&ts)==0);
    return (OSTime)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static void Sleep(unsigned ms) {
    struct timespec delay={ms/1000,(ms%1000)*1000000};
    while(nanosleep(&delay,&delay)!=0) assert(errno==EINTR);
}
#define OSResumeThread(t) start_mock()
#endif
#define OSGetSystemTime() stamp()
#define OSSleepTicks(n) Sleep(n)
#define OSCreateThread(t,f,...) launch(f)
#define OSJoinThread(...) join_mock()

