#ifndef MYEBPF_PMM_H
#define MYEBPF_PMM_H

#include <stdint.h>
#include <stdbool.h>

#define PAGE_SIZE    4096UL

// 宿主测试可另选基址，裸机使用固定的物理内存池。
#ifndef MEMORY_BASE
#define MEMORY_BASE  0x40000000UL
#endif

// 启动时初始化三级位图并永久保留其页框。重复初始化会丢弃全部分配记录。
void pmm_init(void);

// 分配一个物理页框，成功返回页框号，耗尽返回 UINT32_MAX。页框内容不清零。
uint32_t pmm_alloc_frame(void);

// 回收页框，不清零。越界、保留或未分配时返回 false。
bool pmm_free_frame(uint32_t frame_id);

// 返回已分配页框的物理起始地址，越界、保留或未分配时返回 NULL。
uint8_t* pmm_get_frame_addr(uint32_t frame_id);

// MM 内部已知有效的页框号只需做地址换算。
static inline uint8_t* pmm_frame_addr_unchecked(uint32_t frame_id){
    return (uint8_t*)(MEMORY_BASE + frame_id * PAGE_SIZE);
}

#endif
