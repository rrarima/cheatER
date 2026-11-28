#pragma once
// Stand-ins for the PSPSDK, so cheatER's search and CWCheat code compile on a PC for tests.

typedef int SceUID;
typedef unsigned int SceSize;
typedef unsigned int u32;
typedef struct {
    unsigned int TimeStamp;
    unsigned int Buttons;
    unsigned char Lx, Ly;
} SceCtrlData;

#define PSP_O_RDONLY 1
#define PSP_O_WRONLY 2
#define PSP_O_CREAT 4
#define PSP_O_TRUNC 8
#define PSP_SMEM_Low 0
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define PSP_CTRL_CIRCLE 0x2000

int sceIoOpen(const char *path, int flags, int mode);
int sceIoRead(int fd, void *data, unsigned int size);
int sceIoWrite(int fd, const void *data, unsigned int size);
int sceIoLseek(int fd, long offset, int whence);
int sceIoClose(int fd);
int sceIoRemove(const char *path);
SceUID sceKernelAllocPartitionMemory(int partition, const char *name, int type, unsigned int size, void *addr);
void *sceKernelGetBlockHeadAddr(SceUID id);
int sceKernelFreePartitionMemory(SceUID id);
int sceKernelDelayThread(unsigned int us);
void sceKernelDcacheWritebackInvalidateAll(void);
int sceCtrlPeekBufferPositive(SceCtrlData *data, int count);
int scePowerGetCpuClockFrequencyInt(void);
int scePowerGetBusClockFrequencyInt(void);
int scePowerSetClockFrequency(int cpu, int ram, int bus);
void pspDebugScreenSetXY(int x, int y);
void pspDebugScreenPuts(const char *text);
void pspDebugScreenSetTextColor(unsigned int colour);
