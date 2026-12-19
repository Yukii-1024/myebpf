//TODO  目前使用内存地址硬编码，后续需要更改
#include <stdint.h>
#include <stdbool.h>

#define MEMORY_BASE  0x40000000UL
#define MEMORY_SIZE  0x40000000UL
#define PAGE_SIZE    4096UL
#define PAGE_COUNT   (MEMORY_SIZE / PAGE_SIZE)
#define BITMAP_SIZE  (PAGE_COUNT / 8)
#define RESERVED_FRAMES ((BITMAP_SIZE + PAGE_SIZE - 1) / PAGE_SIZE) //页框状态表自身占用内存
static uint8_t* const memory = (uint8_t*)MEMORY_BASE; 

static uint8_t* const bitmap = (uint8_t*)MEMORY_BASE;   //页框状态表
static bool mmu_is_frame_free(uint32_t frame_id){       //页框状态查询
    if((frame_id >= PAGE_COUNT) || (frame_id < RESERVED_FRAMES) )   return false;
    uint32_t byte_index = frame_id / 8;
    uint32_t bit_offset = frame_id % 8;
    uint32_t bit_mask = 1U << bit_offset;
    return !(*(bitmap + byte_index) & bit_mask);
}
