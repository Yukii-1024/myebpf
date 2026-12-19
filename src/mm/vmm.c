#include "vmm.h"
#include "pmm.h"
#include <stddef.h>

#define VMM_SIZE        0x00400000ULL
#define PAGE_SHIFT      12U
#define VMM_PAGE_COUNT  (VMM_SIZE / PAGE_SIZE)

// PFN 占低 18 位，随后依次为 Valid、R、W、X，高 10 位保留为 0。
#define PTE_PFN_MASK    ((1U << 18) - 1U)
#define PTE_VALID       (1U << 18)
#define PTE_PERMISSIONS (VMM_READ | VMM_WRITE | VMM_EXEC)

// 调用前已检查 size 非零，先减再移位，避免向上取整时发生加法溢出。
static uint32_t vmm_page_count(uint64_t size){
    return (uint32_t)((size - 1) >> PAGE_SHIFT) + 1U;
}

static uint32_t vmm_find_free_pages(const uint32_t* table, uint32_t count){
    uint32_t run = 0;
    for(uint32_t vpn = 1; vpn < VMM_PAGE_COUNT; vpn++){
        if(table[vpn] & PTE_VALID){
            run = 0;
            continue;
        }
        run++;
        if(run == count)   return vpn + 1U - count;
    }
    return 0; // 虚拟页 0 永不分配
}

// 有效表项已持有对应的物理页框。释放时 access 为 0，只检查映射。
static bool vmm_check_range(const uint32_t* table, uint64_t addr, uint64_t size, uint32_t access){
    if(!table || addr < PAGE_SIZE || addr >= VMM_SIZE)   return false;
    if(!size || size > VMM_SIZE - addr)   return false;

    uint32_t first = (uint32_t)(addr >> PAGE_SHIFT);
    uint32_t last = (uint32_t)((addr + size - 1) >> PAGE_SHIFT);
    uint32_t required = PTE_VALID | access;
    for(uint32_t vpn = first; vpn <= last; vpn++){
        if((table[vpn] & required) != required)   return false;
    }
    return true;
}

// 调用者已确定这段页表项全部有效。
static void vmm_release_pages(uint32_t* entries, uint32_t count){
    for(uint32_t i = 0; i < count; i++){
        pmm_free_frame(entries[i] & PTE_PFN_MASK);
        entries[i] = 0;
    }
}

uint32_t vmm_create(void){
    uint32_t table_id = pmm_alloc_frame();
    if(table_id == UINT32_MAX)   return UINT32_MAX;

    // PMM 不清零页框，创建页表时清除所有旧表项。
    uint32_t* table = (uint32_t*)pmm_frame_addr_unchecked(table_id);
    for(uint32_t vpn = 0; vpn < VMM_PAGE_COUNT; vpn++){
        table[vpn] = 0;
    }
    return table_id;
}

void vmm_destroy(uint32_t table_id){
    uint32_t* table = (uint32_t*)pmm_get_frame_addr(table_id);
    if(!table)   return;

    // 销毁时页表中可能有空洞。
    for(uint32_t vpn = 1; vpn < VMM_PAGE_COUNT; vpn++){
        if(table[vpn] & PTE_VALID)   vmm_release_pages(&table[vpn], 1);
    }
    pmm_free_frame(table_id);
}

uint64_t vmm_alloc(uint32_t table_id, uint64_t size, uint32_t flags){
    if(!size || size > VMM_SIZE - PAGE_SIZE || (flags & ~PTE_PERMISSIONS))   return UINT64_MAX;
    uint32_t* table = (uint32_t*)pmm_get_frame_addr(table_id);
    if(!table)   return UINT64_MAX;

    uint32_t count = vmm_page_count(size);
    uint32_t first = vmm_find_free_pages(table, count);
    if(!first)   return UINT64_MAX;

    for(uint32_t i = 0; i < count; i++){
        uint32_t frame_id = pmm_alloc_frame();
        if(frame_id == UINT32_MAX){
            // 只回收本次申请中已经映射的前 i 页。
            vmm_release_pages(&table[first], i);
            return UINT64_MAX;
        }
        table[first + i] = frame_id | PTE_VALID | flags;
    }
    return (uint64_t)first << PAGE_SHIFT;
}

bool vmm_free(uint32_t table_id, uint64_t addr, uint64_t size){
    if(addr & (PAGE_SIZE - 1))   return false;
    uint32_t* table = (uint32_t*)pmm_get_frame_addr(table_id);
    if(!vmm_check_range(table, addr, size, 0))   return false;

    // 起址已对齐，向上取整不会引入检查范围之外的虚拟页。
    vmm_release_pages(&table[addr >> PAGE_SHIFT], vmm_page_count(size));
    return true;
}

// 读操作只传入 dst，写操作只传入 src。单核串行执行保证检查后映射不变。
static bool vmm_transfer(uint32_t table_id, uint64_t addr, uint8_t* dst, const uint8_t* src,
                         uint64_t size, uint32_t access){
    const uint32_t* table = (const uint32_t*)pmm_get_frame_addr(table_id);
    if(!vmm_check_range(table, addr, size, access))   return false;

    uint64_t copied = 0;
    while(copied < size){
        uint32_t vpn = (uint32_t)(addr >> PAGE_SHIFT);
        uint64_t offset = addr & (PAGE_SIZE - 1);
        uint64_t chunk = PAGE_SIZE - offset;
        if(chunk > size - copied)   chunk = size - copied;

        // 每次只复制当前页内的字节，下一页的物理页框可能不连续。
        uint32_t frame_id = table[vpn] & PTE_PFN_MASK;
        uint8_t* data = pmm_frame_addr_unchecked(frame_id) + offset;
        uint8_t* to = dst ? dst + copied : data;
        const uint8_t* from = src ? src + copied : data;
        for(uint64_t i = 0; i < chunk; i++){
            to[i] = from[i];
        }
        copied += chunk;
        addr += chunk;
    }
    return true;
}

bool vmm_read(uint32_t table_id, uint64_t addr, void* dst, uint64_t size, uint32_t access){
    if(!dst || (access != VMM_READ && access != VMM_EXEC))   return false;
    return vmm_transfer(table_id, addr, dst, NULL, size, access);
}

bool vmm_write(uint32_t table_id, uint64_t addr, const void* src, uint64_t size){
    if(!src)   return false;
    return vmm_transfer(table_id, addr, NULL, src, size, VMM_WRITE);
}
