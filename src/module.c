
/*

  Module functions (somes functions taken form psplink source by Tyranid)

  By MPH (mphtheone@hotmail.com)

*/

#include "module.h"

#define PARTITION_KERNEL 1
#define PARTITION_USER 2

static int module_looks_valid(SceModule *mod) {
    if ((((long) mod) & 0xFF000000) != 0x88000000) return 0;
    if ((mod->stub_top - mod->ent_top) < 40) return 0;
    return 1;
}

SceUID module_load(const char *path, int flags, int type) {
    SceKernelLMOption option;
    SceUID partition_id;

    partition_id = (type) ? PARTITION_USER : PARTITION_KERNEL;

    memset(&option, 0, sizeof(option));
    option.size = sizeof(option);
    option.mpidtext = partition_id;
    option.mpiddata = partition_id;
    option.position = 0;
    option.access = 1;

    return sceKernelLoadModule(path, flags, (type) ? &option : NULL);
}

u32 module_load_start(const char *path, int flags, int type) {
    SceUID load_result, start_result;
    int status;

    load_result = module_load(path, flags, type);
    if (load_result & 0x80000000) return 1;

    start_result = sceKernelStartModule(load_result, 0, NULL, &status, NULL);
    if (load_result != start_result) return 2;

    return 0;
}

u32 module_unload(const char *name) {
    SceModule *mod;
    SceUID modid;
    u32 ret;

    mod = sceKernelFindModuleByName(name);

    if (mod) {
        modid = mod->modid;

        ret = sceKernelStopModule(modid, 0, NULL, NULL, NULL);
        if (!(ret & 0x80000000)) ret = sceKernelUnloadModule(modid);
    } else
        ret = SCE_KERNEL_ERROR_UNKNOWN_MODULE;

    return ret;
}

u32 module_find_proc(const char *sz_mod, const char *sz_lib, u32 nid) {
    SceModule *mod_p = sceKernelFindModuleByName(sz_mod);
    if (mod_p == NULL) {
        return 0;
    }
    SceLibraryEntryTable *ent_p = (SceLibraryEntryTable *) mod_p->ent_top;
    while ((u32) ent_p < ((u32) mod_p->ent_top + mod_p->ent_size)) {
        if (ent_p->libname != NULL && strcmp(ent_p->libname, sz_lib) == 0) {
            int i;
            int count = ent_p->stubcount + ent_p->vstubcount;
            u32 *nidtable = (u32 *) ent_p->entrytable;
            for (i = 0; i < count; i++) {
                if (nidtable[i] == nid) {
                    u32 proc_addr = nidtable[count + i];
                    return proc_addr;
                }
            }
            return 0;
        }
        ent_p++;
    }
    return 0;
}

SceLibraryEntryTable *module_find_library(SceUID modid, const char *library) {
    SceModule *mod;
    SceLibraryEntryTable *entry_table, *entry_end;

    mod = sceKernelFindModuleByUID(modid);

    if (!module_looks_valid(mod)) return NULL;

    entry_table = (SceLibraryEntryTable *) ((u32 *) mod->ent_top);
    entry_end = (SceLibraryEntryTable *) (((u8 *) mod->ent_top) + mod->ent_size);

    while (entry_table < entry_end) {
        if (entry_table->libname)// first entry (module info) has name = NULL
        {
            if (!(strcmp(entry_table->libname, library))) return entry_table;
        }

        entry_table = (SceLibraryEntryTable *) (((u32 *) entry_table) + entry_table->len);
    }

    return NULL;
}

u32 *module_find_func(SceLibraryEntryTable *entry_table, SceUID nid) {
    u32 *entry;
    int x;

    if (!(entry_table)) return NULL;

    entry = (u32 *) entry_table->entrytable;

    for (x = 0; x < entry_table->stubcount; x++) {
        if (entry[x] == nid) return &entry[x + entry_table->stubcount + entry_table->vstubcount];
    }

    return NULL;
}

u32 *module_find_syscall_func(u32 func) {
    u8 **syscall_table_pointer;
    ModuleSyscallHeader *sysheader;
    u32 *systable;
    int size, x;

    // The kernel syscall table pointer lives in control register 12 of coprocessor 0
    asm("cfc0 %0, $12\n" : "=r"(syscall_table_pointer));

    if (!(syscall_table_pointer)) return NULL;

    sysheader = (ModuleSyscallHeader *) *syscall_table_pointer;

    systable = (u32 *) ((*syscall_table_pointer) + sizeof(ModuleSyscallHeader));

    size = (sysheader->size - sizeof(ModuleSyscallHeader)) / sizeof(u32);

    for (x = 0; x < size; x++) {
        if (systable[x] == func) return &systable[x];
    }

    return NULL;
}

u32 module_hook_addr(u32 *addr, u32 func) {
    int interrupt_state;

    if (!(addr)) return 1;

    interrupt_state = pspSdkDisableInterrupts();

    *addr = func;

    sceKernelDcacheWritebackInvalidateRange(addr, sizeof(addr));
    sceKernelIcacheInvalidateRange(addr, sizeof(addr));

    pspSdkEnableInterrupts(interrupt_state);

    return 0;
}

u32 module_hook_func(ModuleFunc *modfunc, SceUID modid, const char *library, SceUID nid, void *func) {
    u32 *addr;

    if ((!(modfunc)) || (!(library)) || (!(func))) return 1;

    addr = module_find_func(module_find_library(modid, library), nid);

    if (!(addr)) return 2;

    modfunc->addr = *addr;

    modfunc->sysaddr = module_find_syscall_func(modfunc->addr);

    if (!(modfunc->sysaddr)) return 3;

    return module_hook_addr(modfunc->sysaddr, (u32) func);
}

u32 module_restore_func(ModuleFunc *modfunc) {
    if (!(modfunc)) return 1;

    return module_hook_addr(modfunc->sysaddr, modfunc->addr);
}

u32 module_get_func(ModuleFunc *modfunc, SceUID modid, const char *library, SceUID nid) {
    u32 *addr;

    if ((!(modfunc)) || (!(library))) return 1;

    addr = module_find_func(module_find_library(modid, library), nid);

    if (!(addr)) return 2;

    modfunc->addr = *addr;
    modfunc->sysaddr = 0x0;

    return 0;
}

u32 module_patch_for_reload(const char *name) {
    SceModule *mod;
    SceLibraryEntryTable *entry_table, *entry_end;

    mod = sceKernelFindModuleByName(name);

    if (!module_looks_valid(mod)) return 1;

    mod->attribute = 0x1006;
    mod->modname[0] = '*';

    entry_table = (SceLibraryEntryTable *) ((u32 *) mod->ent_top);
    entry_end = (SceLibraryEntryTable *) (((u8 *) mod->ent_top) + mod->ent_size);

    while (entry_table < entry_end) {
        if (entry_table->libname) ((char *) entry_table->libname)[0] = '*';

        entry_table = (SceLibraryEntryTable *) (((u32 *) entry_table) + entry_table->len);
    }

    return 0;
}
