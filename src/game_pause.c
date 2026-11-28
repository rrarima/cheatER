#include <pspkernel.h>
#include <pspthreadman.h>
#include <pspthreadman_kernel.h>

#include "game_pause.h"


#define MAX_THREAD 64
static int thread_count_start, thread_count_now, pauseuid = -1;
static SceUID thread_buf_start[MAX_THREAD], thread_buf_now[MAX_THREAD];

static int keeps_running_during_pause(SceUID tid, SceUID pause_thid) {
    int i;
    for (i = 0; i < thread_count_start; i++) {
        if ((tid == thread_buf_start[i]) || (tid == pause_thid))
            return 1;
    }
    return 0;
}

void game_threads_snapshot(void) {
    sceKernelGetThreadmanIdList(SCE_KERNEL_TMID_Thread, thread_buf_start, MAX_THREAD, &thread_count_start);
}

void game_pause(SceUID thid) {
    if (pauseuid >= 0)
        return;
    pauseuid = thid;
    sceKernelGetThreadmanIdList(SCE_KERNEL_TMID_Thread, thread_buf_now, MAX_THREAD, &thread_count_now);
    int i;
    for (i = 0; i < thread_count_now; i++) {
        if (!keeps_running_during_pause(thread_buf_now[i], thid))
            sceKernelSuspendThread(thread_buf_now[i]);
    }
}

void game_resume(SceUID thid) {
    if (pauseuid != thid)
        return;
    pauseuid = -1;
    int i;
    for (i = 0; i < thread_count_now; i++) {
        if (!keeps_running_during_pause(thread_buf_now[i], thid))
            sceKernelResumeThread(thread_buf_now[i]);
    }
}
