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
//TODO 后续初始化时需要将页框表中RESERVED_FRAMES初始化为1,为页框状态表自身的占用
static bool mmu_is_frame_free(uint32_t frame_id){       //页框状态查询
    if((frame_id >= PAGE_COUNT) || (frame_id < RESERVED_FRAMES) )   return false;

    uint32_t byte_index = frame_id / 8;
    uint32_t bit_offset = frame_id % 8;
    uint32_t bit_mask = 1U << bit_offset;

    return !(*(bitmap + byte_index) & bit_mask);
}

static void mmu_mark_frame_used(uint32_t frame_id){     //内存分配
    if(frame_id >= PAGE_COUNT)   return;

    uint32_t byte_index = frame_id / 8;
    uint32_t bit_offset = frame_id % 8;
    uint32_t bit_mask = 1U << bit_offset;
    *(bitmap + byte_index) |= bit_mask;
    return;
}

static void mmu_mark_frame_free(uint32_t frame_id){     //内存释放
    if((frame_id >= PAGE_COUNT) || (frame_id < RESERVED_FRAMES))   return;

    uint32_t byte_index = frame_id / 8;
    uint32_t bit_offset = frame_id % 8;
    uint32_t bit_mask = 1U << bit_offset;
    *(bitmap + byte_index) &= ~bit_mask;
    return;
}

static void mmu_bitmap_init(void){                      //页框表初始化
    for (uint32_t i = 0;i < BITMAP_SIZE;i++){
        *(bitmap + i) = 0;
    }

    for(uint32_t offset = 0;offset < RESERVED_FRAMES;offset++){
        mmu_mark_frame_used(offset);
    }
    return;
}


