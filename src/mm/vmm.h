#ifndef MYEBPF_VMM_H
#define MYEBPF_VMM_H

#include <stdint.h>
#include <stdbool.h>

#define VMM_READ    (1U << 19)
#define VMM_WRITE   (1U << 20)
#define VMM_EXEC    (1U << 21)

// 仅供可信运行时使用。table_id 由运行时保管，销毁后立即失效。
// 创建 4 MiB 虚拟地址空间，保留第 0 页。返回页表页框号，失败返回 UINT32_MAX。
uint32_t vmm_create(void);

// 先回收所有仍映射的数据页，再回收页表。PMM 无法解析句柄时无操作。
void vmm_destroy(uint32_t table_id);

// size 均以字节计，零长度请求失败。申请向上取整到整页，数据不清零。
// flags 仅允许上述权限位的任意组合。返回首个可用的连续区间起址，失败返回 UINT64_MAX。
uint64_t vmm_alloc(uint32_t table_id, uint64_t size, uint32_t flags);

// addr 须页对齐，size 向上取整到整页。允许部分或跨申请释放，失败不改变映射。
bool vmm_free(uint32_t table_id, uint64_t addr, uint64_t size);

// 宿主缓冲区由运行时保证有效且足够大。access 只允许 VMM_READ 或 VMM_EXEC。
// 读取失败时返回 false，dst 保持不变。
bool vmm_read(uint32_t table_id, uint64_t addr, void* dst, uint64_t size, uint32_t access);

// 写入要求整个区间都有 VMM_WRITE 权限，失败时返回 false，目标数据保持不变。
bool vmm_write(uint32_t table_id, uint64_t addr, const void* src, uint64_t size);

#endif
