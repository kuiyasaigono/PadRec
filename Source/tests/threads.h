/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the same recording worker on its own Windows thread. */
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
#define OSGetSystemTime() stamp()
#define OSSleepTicks(n) Sleep(n)
#define OSCreateThread(t,f,...) launch(f)
#define OSResumeThread(t) ResumeThread(mock_thread)
#define OSJoinThread(...) join_mock()

