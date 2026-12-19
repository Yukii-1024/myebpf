#include "pmm.h"
#include <stddef.h>

#define MEMORY_SIZE  0x40000000UL
#define PAGE_COUNT   (MEMORY_SIZE / PAGE_SIZE)

#define BITMAP_WORD_BITS 64U
#define BITMAP_L0_SIZE (PAGE_COUNT / 8)
#define BITMAP_L1_SIZE (BITMAP_L0_SIZE / BITMAP_WORD_BITS)
#define BITMAP_L2_SIZE (BITMAP_L1_SIZE / BITMAP_WORD_BITS)
#define BITMAP_TOTAL_SIZE (BITMAP_L0_SIZE + BITMAP_L1_SIZE + BITMAP_L2_SIZE)
#define RESERVED_FRAMES ((BITMAP_TOTAL_SIZE + PAGE_SIZE - 1) / PAGE_SIZE)

// L0 每位表示一个页框是否占用，L1、L2 每位表示下层对应的 64 位是否全满。
static uint64_t* const bitmap_l0 = (uint64_t*)MEMORY_BASE;
static uint64_t* const bitmap_l1 = (uint64_t*)(MEMORY_BASE + BITMAP_L0_SIZE);
static uint64_t* const bitmap_l2 = (uint64_t*)(MEMORY_BASE + BITMAP_L0_SIZE + BITMAP_L1_SIZE);

static bool pmm_is_frame_used(uint32_t frame_id){
    if(frame_id < RESERVED_FRAMES || frame_id >= PAGE_COUNT)   return false;

    uint64_t bit_mask = 1ULL << (frame_id % BITMAP_WORD_BITS);
    return (bitmap_l0[frame_id / BITMAP_WORD_BITS] & bit_mask) != 0;
}

void pmm_init(void){
    uint8_t* bitmap = (uint8_t*)MEMORY_BASE;
    for(uint32_t i = 0; i < BITMAP_TOTAL_SIZE; i++){
        bitmap[i] = 0;
    }

    // 三级位图占用前 9 帧，均在 L0 的第一个字内。
    bitmap_l0[0] = (1ULL << RESERVED_FRAMES) - 1;
}

uint32_t pmm_alloc_frame(void){
    if(*bitmap_l2 == UINT64_MAX)   return UINT32_MAX;

    // 上层的空位指向一个未满的下层字，逐级取反并定位最低空位。
    uint32_t l1_index = (uint32_t)__builtin_ctzll(~*bitmap_l2);
    uint32_t l1_bit = (uint32_t)__builtin_ctzll(~bitmap_l1[l1_index]);
    uint32_t l0_index = l1_index * BITMAP_WORD_BITS + l1_bit;
    uint32_t l0_bit = (uint32_t)__builtin_ctzll(~bitmap_l0[l0_index]);

    bitmap_l0[l0_index] |= 1ULL << l0_bit;
    if(bitmap_l0[l0_index] == UINT64_MAX){
        bitmap_l1[l1_index] |= 1ULL << l1_bit;
        if(bitmap_l1[l1_index] == UINT64_MAX)   *bitmap_l2 |= 1ULL << l1_index;
    }
    return l0_index * BITMAP_WORD_BITS + l0_bit;
}

bool pmm_free_frame(uint32_t frame_id){
    if(!pmm_is_frame_used(frame_id))   return false;

    // 只有从满变为未满的字才需要更新上层摘要。
    uint32_t l0_index = frame_id / BITMAP_WORD_BITS;
    bool l0_was_full = bitmap_l0[l0_index] == UINT64_MAX;
    bitmap_l0[l0_index] &= ~(1ULL << (frame_id % BITMAP_WORD_BITS));
    if(!l0_was_full)   return true;

    uint32_t l1_index = l0_index / BITMAP_WORD_BITS;
    bool l1_was_full = bitmap_l1[l1_index] == UINT64_MAX;
    bitmap_l1[l1_index] &= ~(1ULL << (l0_index % BITMAP_WORD_BITS));
    if(l1_was_full)   *bitmap_l2 &= ~(1ULL << l1_index);
    return true;
}

uint8_t* pmm_get_frame_addr(uint32_t frame_id){
    if(!pmm_is_frame_used(frame_id))   return NULL;
    return pmm_frame_addr_unchecked(frame_id);
}
