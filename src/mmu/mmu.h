#ifndef MYEBPF_MMU_H
#define MYEBPF_MMU_H

#include <stdint.h>
#include <stdbool.h>

#define PAGE_SIZE    4096UL

void mmu_init(void);                                    //初始化三级位图并标记保留页框，无返回

uint32_t mmu_alloc_frame(void);                         //分配一个物理页框，成功返回页框编号，失败返回 UINT32_MAX

bool mmu_free_frame(uint32_t frame_id);                 //回收一个物理页框，成功返回 true，失败返回 false

uint8_t* mmu_get_frame_addr(uint32_t frame_id);         //返回页框的物理起始地址，越界、保留或未分配时返回 NULL

#endif
