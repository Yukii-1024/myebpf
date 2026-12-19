#ifndef MYEBPF_VMM_H
#define MYEBPF_VMM_H

#include <stdint.h>
#include <stdbool.h>

#define VMM_READ    (1U << 19)
#define VMM_WRITE   (1U << 20)
#define VMM_EXEC    (1U << 21)

// 创建虚拟地址空间，返回页表所在页框号，失败返回 UINT32_MAX
uint32_t vmm_create(void);

// 销毁虚拟地址空间，回收所有相关页框
void vmm_destroy(uint32_t table_id);

// 申请连续虚拟内存，返回虚拟起始地址，失败返回 UINT64_MAX
uint64_t vmm_alloc(uint32_t table_id, uint64_t size, uint32_t flags);

// 释放指定范围的虚拟内存
bool vmm_free(uint32_t table_id, uint64_t addr, uint64_t size);

// 读取虚拟内存，access 仅允许 VMM_READ 或 VMM_EXEC
bool vmm_read(uint32_t table_id, uint64_t addr, void* dst, uint64_t size, uint32_t access);

// 写入虚拟内存，检查 VMM_WRITE 权限
bool vmm_write(uint32_t table_id, uint64_t addr, const void* src,uint64_t size);

#endif
