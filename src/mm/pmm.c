#include "pmm.h"
#include <stddef.h>

// 宿主测试可在编译时指定其他页对齐基址，以避开已占用的地址区间。
#ifndef MEMORY_BASE
#define MEMORY_BASE  0x40000000UL
#endif
#define MEMORY_SIZE  0x40000000UL
#define PAGE_COUNT   (MEMORY_SIZE / PAGE_SIZE)
#define BITMAP_SIZE  (PAGE_COUNT / 8)
#define BITMAP_WORD_BITS 64U
#define BITMAP_L1_SIZE (BITMAP_SIZE / BITMAP_WORD_BITS)
#define BITMAP_L2_SIZE (BITMAP_L1_SIZE / BITMAP_WORD_BITS)
#define BITMAP_TOTAL_SIZE (BITMAP_SIZE + BITMAP_L1_SIZE + BITMAP_L2_SIZE)
#define RESERVED_FRAMES ((BITMAP_TOTAL_SIZE + PAGE_SIZE - 1) / PAGE_SIZE) //三级位图自身占用内存

_Static_assert(MEMORY_BASE % PAGE_SIZE == 0, "PMM base must be page aligned");
// 分配时只读取一个 L2 字，要求三级位图恰好覆盖整个内存池。
_Static_assert(PAGE_COUNT == BITMAP_WORD_BITS * BITMAP_WORD_BITS * BITMAP_WORD_BITS,
               "PMM requires exactly one full L2 word");

static uint8_t* const memory = (uint8_t*)MEMORY_BASE;

static uint64_t* const bitmap_l0 = (uint64_t*)MEMORY_BASE; //L0 页框状态表
static uint64_t* const bitmap_l1 = (uint64_t*)(MEMORY_BASE + BITMAP_SIZE); //L1 每位表示64个页框是否全满
static uint64_t* const bitmap_l2 = (uint64_t*)(MEMORY_BASE + BITMAP_SIZE + BITMAP_L1_SIZE); //L2 每位表示L1中64位是否全满

static bool pmm_is_frame_used(uint32_t frame_id){
    if((frame_id >= PAGE_COUNT) || (frame_id < RESERVED_FRAMES))   return false;

    uint64_t bit_mask = 1ULL << (frame_id % BITMAP_WORD_BITS);
    return (bitmap_l0[frame_id / BITMAP_WORD_BITS] & bit_mask) != 0;
}

static void pmm_mark_frame_used(uint32_t frame_id){     //内存分配
    if(frame_id >= PAGE_COUNT)   return;

    uint32_t l0_index = frame_id / BITMAP_WORD_BITS;
    uint64_t* l0_word = bitmap_l0 + l0_index;
    uint64_t bit_mask = 1ULL << (frame_id % BITMAP_WORD_BITS);
    if(*l0_word & bit_mask)   return;

    *l0_word |= bit_mask;
    if(*l0_word != UINT64_MAX)   return;

    uint32_t l1_index = l0_index / BITMAP_WORD_BITS;
    uint64_t* l1_word = bitmap_l1 + l1_index;
    *l1_word |= 1ULL << (l0_index % BITMAP_WORD_BITS);
    if(*l1_word == UINT64_MAX)   *bitmap_l2 |= 1ULL << l1_index;
    return;
}

static void pmm_mark_frame_free(uint32_t frame_id){     //内存释放
    if((frame_id >= PAGE_COUNT) || (frame_id < RESERVED_FRAMES))   return;

    uint32_t l0_index = frame_id / BITMAP_WORD_BITS;
    uint64_t* l0_word = bitmap_l0 + l0_index;
    bool l0_was_full = (*l0_word == UINT64_MAX);
    *l0_word &= ~(1ULL << (frame_id % BITMAP_WORD_BITS));
    if(!l0_was_full)   return;

    uint32_t l1_index = l0_index / BITMAP_WORD_BITS;
    uint64_t* l1_word = bitmap_l1 + l1_index;
    bool l1_was_full = (*l1_word == UINT64_MAX);
    *l1_word &= ~(1ULL << (l0_index % BITMAP_WORD_BITS));
    if(l1_was_full)   *bitmap_l2 &= ~(1ULL << l1_index);
    return;
}

uint32_t pmm_alloc_frame(void){                         //物理页框分配
    uint64_t free_bits = ~*bitmap_l2;
    if(!free_bits)   return UINT32_MAX;

    // 每级先排除全满的情况，ctzll 的输入非零，返回值在 [0, 63]。
    uint32_t l1_index = (uint32_t)__builtin_ctzll(free_bits);
    free_bits = ~bitmap_l1[l1_index];
    if(!free_bits)   return UINT32_MAX;

    uint32_t l0_index = l1_index * BITMAP_WORD_BITS + (uint32_t)__builtin_ctzll(free_bits);
    free_bits = ~bitmap_l0[l0_index];
    if(!free_bits)   return UINT32_MAX;

    uint32_t frame_id = l0_index * BITMAP_WORD_BITS + (uint32_t)__builtin_ctzll(free_bits);
    pmm_mark_frame_used(frame_id);
    return frame_id;
}

bool pmm_free_frame(uint32_t frame_id){                 //物理页框回收
    if(!pmm_is_frame_used(frame_id))   return false;

    pmm_mark_frame_free(frame_id);
    return true;
}

uint8_t* pmm_get_frame_addr(uint32_t frame_id){         //获取物理页框起始地址
    if(!pmm_is_frame_used(frame_id))   return NULL;

    return memory + frame_id * PAGE_SIZE;
}

void pmm_init(void){                                    //页框表初始化
    for(uint32_t i = 0; i < BITMAP_TOTAL_SIZE; i++){
        memory[i] = 0;
    }

    for(uint32_t offset = 0; offset < RESERVED_FRAMES; offset++){
        pmm_mark_frame_used(offset);
    }
}
