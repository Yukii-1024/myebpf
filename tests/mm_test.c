#define _GNU_SOURCE
#include "mm/pmm.h"
#include "mm/vmm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

// Linux 只提供后备内存。默认使用裸机基址，按设计值独立核对 PMM 布局。
#ifndef MEMORY_BASE
#define MEMORY_BASE     0x40000000UL
#endif
#define POOL_SIZE       0x40000000UL
#define FRAME_COUNT     262144U
#define RESERVED_FRAMES 9U
#define VM_SIZE         0x00400000UL
#define PFN_MASK        0x3ffffU
#define VALID           (1U << 18)
#define RW              (VMM_READ | VMM_WRITE)
#define RWX             (RW | VMM_EXEC)

#define CHECK(expr) do { \
    if(!(expr)){ \
        fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while(0)

static uint8_t input[PAGE_SIZE + 37];
static uint8_t output[sizeof(input)];

// 从 L0 独立重算两层摘要，避免只通过分配顺序推断位图是否正确。
static void check_summaries(void){
    const uint64_t* l0 = (const uint64_t*)MEMORY_BASE;
    const uint64_t* l1 = l0 + 4096;
    const uint64_t* l2 = l1 + 64;
    uint64_t expected_l2 = 0;
    for(uint32_t i = 0; i < 64; i++){
        uint64_t expected_l1 = 0;
        for(uint32_t j = 0; j < 64; j++){
            if(l0[i * 64 + j] == UINT64_MAX)   expected_l1 |= 1ULL << j;
        }
        CHECK(l1[i] == expected_l1);
        if(expected_l1 == UINT64_MAX)   expected_l2 |= 1ULL << i;
    }
    CHECK(*l2 == expected_l2);
}

static void check_empty_pool(void){
    const uint64_t* l0 = (const uint64_t*)MEMORY_BASE;
    CHECK(l0[0] == (1ULL << RESERVED_FRAMES) - 1);
    for(uint32_t i = 1; i < 4096; i++)   CHECK(l0[i] == 0);
    check_summaries();
}

static void test_pmm_init(void){
    memset((void*)MEMORY_BASE, 0xff, (RESERVED_FRAMES + 1) * PAGE_SIZE);
    pmm_init();
    check_empty_pool();
    for(uint32_t i = 0; i < RESERVED_FRAMES; i++){
        CHECK(!pmm_free_frame(i));
        CHECK(!pmm_get_frame_addr(i));
    }
    CHECK(!pmm_free_frame(FRAME_COUNT));
    CHECK(!pmm_free_frame(UINT32_MAX));
    CHECK(!pmm_get_frame_addr(FRAME_COUNT));
    CHECK(!pmm_get_frame_addr(UINT32_MAX));

    uint32_t frame = pmm_alloc_frame();
    CHECK(frame == RESERVED_FRAMES);
    uint8_t* data = pmm_get_frame_addr(frame);
    CHECK(data && data[0] == 0xff);
    memset(data, 0x5a, PAGE_SIZE);
    CHECK(pmm_free_frame(frame));
    CHECK(!pmm_get_frame_addr(frame));
    CHECK(!pmm_free_frame(frame));
    CHECK(data[0] == 0x5a && data[PAGE_SIZE - 1] == 0x5a);
    CHECK(pmm_alloc_frame() == frame);
    CHECK(pmm_get_frame_addr(frame) == data);
    for(uint32_t i = 0; i < PAGE_SIZE; i++)   CHECK(data[i] == 0x5a);
    CHECK(pmm_free_frame(frame));
}

static void test_pmm_exhaustion(void){
    for(uint32_t i = RESERVED_FRAMES; i < FRAME_COUNT; i++){
        CHECK(pmm_alloc_frame() == i);
        CHECK(pmm_get_frame_addr(i) == (uint8_t*)(MEMORY_BASE + i * PAGE_SIZE));
        if(i == 63 || i == 64 || i == 4096 || i % 4096 == 4095)   check_summaries();
    }
    CHECK(pmm_alloc_frame() == UINT32_MAX);

    // 反序打洞，再按最低空闲位分配，覆盖每级的最高位和相邻字的最低位。
    const uint32_t holes[] = {9, 63, 64, 4095, 4096, 8191, 8192, FRAME_COUNT - 1};
    size_t count = sizeof(holes) / sizeof(holes[0]);
    for(size_t i = count; i > 0; i--){
        CHECK(pmm_free_frame(holes[i - 1]));
        CHECK(!pmm_free_frame(holes[i - 1]));
        check_summaries();
    }
    for(size_t i = 0; i < count; i++){
        CHECK(pmm_alloc_frame() == holes[i]);
        check_summaries();
    }
    CHECK(pmm_alloc_frame() == UINT32_MAX);
    for(uint32_t i = RESERVED_FRAMES; i < FRAME_COUNT; i++){
        CHECK(pmm_free_frame(i));
        CHECK(!pmm_get_frame_addr(i));
    }
    check_empty_pool();
    CHECK(pmm_alloc_frame() == RESERVED_FRAMES);
    CHECK(pmm_free_frame(RESERVED_FRAMES));
}

static const uint32_t* page_table(uint32_t id){
    const uint32_t* table = (const uint32_t*)pmm_get_frame_addr(id);
    CHECK(table);
    return table;
}

static void test_vmm_create(void){
    uint32_t dirty = pmm_alloc_frame();
    CHECK(dirty == RESERVED_FRAMES);
    memset(pmm_get_frame_addr(dirty), 0xff, PAGE_SIZE);
    CHECK(pmm_free_frame(dirty));

    uint32_t id = vmm_create();
    CHECK(id == dirty);
    const uint32_t* table = page_table(id);
    for(uint32_t i = 0; i < 1024; i++)   CHECK(table[i] == 0);
    CHECK(vmm_alloc(id, 1, RW) == PAGE_SIZE);
    CHECK(table[0] == 0);
    CHECK(table[1] == (VALID | RW | (id + 1)));
    uint8_t value = 0xa3;
    CHECK(vmm_write(id, PAGE_SIZE, &value, 1));
    vmm_destroy(id);
    check_empty_pool();

    // 同一数据页被新 VM 复用时，旧内容仍然可读。
    id = vmm_create();
    CHECK(vmm_alloc(id, PAGE_SIZE, VMM_READ) == PAGE_SIZE);
    value = 0;
    CHECK(vmm_read(id, PAGE_SIZE, &value, 1, VMM_READ));
    CHECK(value == 0xa3);
    vmm_destroy(id);

    const uint32_t invalid[] = {0, RESERVED_FRAMES - 1, id, FRAME_COUNT, UINT32_MAX};
    for(size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++){
        uint32_t bad = invalid[i];
        CHECK(vmm_alloc(bad, 1, RW) == UINT64_MAX);
        CHECK(!vmm_free(bad, PAGE_SIZE, 1));
        CHECK(!vmm_read(bad, PAGE_SIZE, &value, 1, VMM_READ));
        CHECK(!vmm_write(bad, PAGE_SIZE, &value, 1));
        vmm_destroy(bad);
    }
}

static void test_vmm_bounds(void){
    uint32_t id = vmm_create();
    CHECK(id != UINT32_MAX);
    CHECK(vmm_alloc(id, 0, RW) == UINT64_MAX);
    CHECK(vmm_alloc(id, UINT64_MAX, RW) == UINT64_MAX);
    CHECK(vmm_alloc(id, VM_SIZE - PAGE_SIZE + 1, RW) == UINT64_MAX);
    CHECK(vmm_alloc(id, 1, 1U) == UINT64_MAX);
    CHECK(vmm_alloc(id, 1, RW | VALID) == UINT64_MAX);
    CHECK(vmm_alloc(id, 1, RW | (1U << 22)) == UINT64_MAX);
    CHECK(vmm_alloc(id, 1, UINT32_MAX) == UINT64_MAX);
    CHECK(vmm_alloc(id, VM_SIZE - PAGE_SIZE, RWX) == PAGE_SIZE);
    CHECK(vmm_alloc(id, 1, RW) == UINT64_MAX);

    uint8_t value = 0x73;
    CHECK(vmm_write(id, VM_SIZE - 1, &value, 1));
    CHECK(!vmm_read(id, PAGE_SIZE, NULL, 1, VMM_READ));
    CHECK(!vmm_write(id, PAGE_SIZE, NULL, 1));
    CHECK(!vmm_free(id, PAGE_SIZE + 1, PAGE_SIZE));
    const uint64_t invalid[][2] = {
        {0, PAGE_SIZE}, {PAGE_SIZE - 1, 2}, {PAGE_SIZE, 0}, {PAGE_SIZE, UINT64_MAX},
        {VM_SIZE - PAGE_SIZE, PAGE_SIZE + 1}, {VM_SIZE - 1, 2}, {VM_SIZE, 1},
        {(1ULL << 44) + PAGE_SIZE, 1}, {UINT64_MAX - PAGE_SIZE + 1, PAGE_SIZE}, {UINT64_MAX, 1}
    };
    for(size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++){
        uint64_t addr = invalid[i][0];
        uint64_t size = invalid[i][1];
        CHECK(!vmm_read(id, addr, output, size, VMM_READ));
        CHECK(!vmm_write(id, addr, input, size));
        CHECK(!vmm_free(id, addr, size));
    }
    value = 0;
    CHECK(vmm_read(id, VM_SIZE - 1, &value, 1, VMM_EXEC));
    CHECK(value == 0x73);
    CHECK(vmm_free(id, PAGE_SIZE, VM_SIZE - PAGE_SIZE));
    for(uint32_t i = 0; i < 1024; i++)   CHECK(page_table(id)[i] == 0);
    vmm_destroy(id);
}

static void test_vmm_first_fit(void){
    uint32_t id = vmm_create();
    uint64_t a = vmm_alloc(id, 2 * PAGE_SIZE + 1, RW);
    uint64_t b = vmm_alloc(id, 3 * PAGE_SIZE, RW);
    CHECK(a == PAGE_SIZE && b == 4 * PAGE_SIZE);
    CHECK(vmm_alloc(id, 1, RW) == 7 * PAGE_SIZE);
    CHECK(vmm_free(id, a + PAGE_SIZE, 1));
    CHECK(!vmm_free(id, a + PAGE_SIZE, 1));
    CHECK(!vmm_free(id, a, 3 * PAGE_SIZE));
    CHECK(vmm_write(id, a, input, 1));
    CHECK(vmm_write(id, a + 2 * PAGE_SIZE, input, 1));

    // 第二个空洞跨越两次申请。两页申请跳过第一个空洞，一页申请再复用它。
    CHECK(vmm_free(id, b + 2 * PAGE_SIZE, PAGE_SIZE + 1));
    CHECK(vmm_alloc(id, PAGE_SIZE + 1, RW) == b + 2 * PAGE_SIZE);
    CHECK(vmm_alloc(id, 1, RW) == a + PAGE_SIZE);
    CHECK(vmm_free(id, a, 7 * PAGE_SIZE));
    CHECK(!vmm_free(id, a, 1));
    vmm_destroy(id);
}

static void test_vmm_fragmentation(void){
    uint32_t id = vmm_create();
    CHECK(vmm_alloc(id, VM_SIZE - PAGE_SIZE, RW) == PAGE_SIZE);
    for(uint64_t addr = PAGE_SIZE; addr < VM_SIZE; addr += 2 * PAGE_SIZE){
        CHECK(vmm_free(id, addr, 1));
    }
    CHECK(vmm_alloc(id, PAGE_SIZE + 1, RW) == UINT64_MAX);
    CHECK(vmm_alloc(id, 1, RW) == PAGE_SIZE);
    vmm_destroy(id);
}

static void test_vmm_permissions(void){
    uint32_t id = vmm_create();
    const uint32_t flags[] = {
        0, VMM_READ, VMM_WRITE, VMM_EXEC, RW, VMM_READ | VMM_EXEC, VMM_WRITE | VMM_EXEC, RWX
    };
    for(uint32_t i = 0; i < sizeof(flags) / sizeof(flags[0]); i++){
        uint64_t addr = vmm_alloc(id, 1, flags[i]);
        CHECK(addr == (i + 1) * PAGE_SIZE);
        CHECK(page_table(id)[i + 1] == (VALID | flags[i] | (id + 1 + i)));
        CHECK(vmm_write(id, addr, input, 1) == ((flags[i] & VMM_WRITE) != 0));
        CHECK(vmm_read(id, addr, output, 1, VMM_READ) == ((flags[i] & VMM_READ) != 0));
        CHECK(vmm_read(id, addr, output, 1, VMM_EXEC) == ((flags[i] & VMM_EXEC) != 0));
    }
    const uint32_t invalid[] = {0, VMM_WRITE, RW, VMM_READ | VMM_EXEC, RWX, UINT32_MAX};
    for(size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++){
        CHECK(!vmm_read(id, 8 * PAGE_SIZE, output, 1, invalid[i]));
    }
    CHECK(vmm_free(id, PAGE_SIZE, 8 * PAGE_SIZE));
    vmm_destroy(id);
}

static void test_vmm_isolation(void){
    uint32_t a = vmm_create();
    uint32_t b = vmm_create();
    CHECK(a != b && a != UINT32_MAX && b != UINT32_MAX);
    CHECK(vmm_alloc(a, 1, RW) == PAGE_SIZE);
    CHECK(vmm_alloc(b, 1, RW) == PAGE_SIZE);
    CHECK((page_table(a)[1] & PFN_MASK) != (page_table(b)[1] & PFN_MASK));
    uint8_t first = 0x11;
    uint8_t second = 0x22;
    CHECK(vmm_write(a, PAGE_SIZE, &first, 1));
    CHECK(vmm_write(b, PAGE_SIZE, &second, 1));
    CHECK(vmm_read(a, PAGE_SIZE, output, 1, VMM_READ) && output[0] == first);
    vmm_destroy(a);
    CHECK(vmm_read(b, PAGE_SIZE, output, 1, VMM_READ) && output[0] == second);
    vmm_destroy(b);
}

static void test_vmm_scattered_io(void){
    uint32_t id = vmm_create();
    // 在三个数据页之间插入两个可信模块持有的页框。
    uint32_t first = pmm_alloc_frame();
    uint32_t guard1 = pmm_alloc_frame();
    uint32_t middle = pmm_alloc_frame();
    uint32_t guard2 = pmm_alloc_frame();
    CHECK(pmm_free_frame(first));
    CHECK(pmm_free_frame(middle));
    memset(pmm_get_frame_addr(guard1), 0x55, PAGE_SIZE);
    memset(pmm_get_frame_addr(guard2), 0xaa, PAGE_SIZE);
    CHECK(vmm_alloc(id, 3 * PAGE_SIZE, RWX) == PAGE_SIZE);
    const uint32_t* table = page_table(id);
    CHECK((table[1] & PFN_MASK) == first);
    CHECK((table[2] & PFN_MASK) == middle);
    CHECK((table[3] & PFN_MASK) == guard2 + 1);

    uint64_t addr = 2 * PAGE_SIZE - 11;
    CHECK(vmm_write(id, addr, input, sizeof(input)));
    CHECK(memcmp(pmm_get_frame_addr(first) + PAGE_SIZE - 11, input, 11) == 0);
    CHECK(memcmp(pmm_get_frame_addr(middle), input + 11, PAGE_SIZE) == 0);
    CHECK(memcmp(pmm_get_frame_addr(guard2 + 1), input + PAGE_SIZE + 11, 26) == 0);
    CHECK(vmm_read(id, addr, output, sizeof(output), VMM_EXEC));
    CHECK(memcmp(input, output, sizeof(input)) == 0);
    memset(output, 0, sizeof(output));
    CHECK(vmm_read(id, addr, output, sizeof(output), VMM_READ));
    CHECK(memcmp(input, output, sizeof(input)) == 0);
    vmm_destroy(id);
    for(uint32_t i = 0; i < PAGE_SIZE; i++){
        CHECK(pmm_get_frame_addr(guard1)[i] == 0x55);
        CHECK(pmm_get_frame_addr(guard2)[i] == 0xaa);
    }
    CHECK(pmm_free_frame(guard1));
    CHECK(pmm_free_frame(guard2));
}

static void test_vmm_atomic_io(void){
    uint32_t id = vmm_create();
    CHECK(vmm_alloc(id, 2 * PAGE_SIZE, RWX) == PAGE_SIZE);
    uint64_t addr = 2 * PAGE_SIZE - 11;
    size_t prefix = PAGE_SIZE + 11;
    CHECK(vmm_write(id, addr, input, prefix));
    // 第三页分别为未映射、仅执行、只读。失败不得复制前两页的任何字节。
    const uint32_t last[] = {0, VMM_EXEC, VMM_READ};
    for(size_t i = 0; i < sizeof(last) / sizeof(last[0]); i++){
        if(last[i])   CHECK(vmm_alloc(id, 1, last[i]) == 3 * PAGE_SIZE);
        uint32_t access = last[i] == VMM_READ ? VMM_EXEC : VMM_READ;
        memset(output, 0x6b, sizeof(output));
        CHECK(!vmm_read(id, addr, output, sizeof(output), access));
        for(size_t j = 0; j < sizeof(output); j++)   CHECK(output[j] == 0x6b);
        CHECK(!vmm_write(id, addr, output, sizeof(output)));
        CHECK(vmm_read(id, addr, output, prefix, VMM_READ));
        CHECK(memcmp(input, output, prefix) == 0);
        if(last[i])   CHECK(vmm_free(id, 3 * PAGE_SIZE, 1));
    }
    vmm_destroy(id);
}

static void test_vmm_invalid_frame(void){
    uint32_t id = vmm_create();
    CHECK(vmm_alloc(id, 2 * PAGE_SIZE, RW) == PAGE_SIZE);
    CHECK(vmm_write(id, 2 * PAGE_SIZE - 1, input, 2));
    // 仅在测试中改写第二个 PTE，验证预检会拒绝保留页框和空闲页框。
    uint32_t* table = (uint32_t*)pmm_get_frame_addr(id);
    CHECK(table);
    uint32_t saved = table[2];
    const uint32_t invalid[] = {0, RESERVED_FRAMES - 1, FRAME_COUNT - 1};
    for(size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++){
        table[2] = VALID | RW | invalid[i];
        output[0] = output[1] = 0xff;
        CHECK(!vmm_read(id, 2 * PAGE_SIZE - 1, output, 2, VMM_READ));
        CHECK(output[0] == 0xff && output[1] == 0xff);
        CHECK(!vmm_write(id, 2 * PAGE_SIZE - 1, output, 2));
        CHECK(!vmm_free(id, PAGE_SIZE, 2 * PAGE_SIZE));
        CHECK(table[2] == (VALID | RW | invalid[i]));
    }
    table[2] = saved;
    CHECK(vmm_read(id, 2 * PAGE_SIZE - 1, output, 2, VMM_READ));
    CHECK(memcmp(input, output, 2) == 0);
    vmm_destroy(id);
}

static void test_vmm_rollback(void){
    uint32_t id = vmm_create();
    CHECK(vmm_alloc(id, 1, RW) == PAGE_SIZE);
    CHECK(vmm_write(id, PAGE_SIZE, input, 1));
    const uint32_t* table = page_table(id);
    uint32_t saved = table[1];
    // 用真实 PMM 占满池中除最后六帧之外的所有空闲页框。
    for(uint32_t i = RESERVED_FRAMES + 2; i < FRAME_COUNT - 6; i++){
        CHECK(pmm_alloc_frame() == i);
    }
    CHECK(vmm_alloc(id, 10 * PAGE_SIZE, RW) == UINT64_MAX);
    CHECK(table[1] == saved);
    CHECK(vmm_read(id, PAGE_SIZE, output, 1, VMM_READ) && output[0] == input[0]);
    for(uint32_t i = 2; i < 1024; i++)   CHECK(table[i] == 0);
    for(uint32_t i = FRAME_COUNT - 6; i < FRAME_COUNT; i++)   CHECK(!pmm_get_frame_addr(i));
    check_summaries();

    CHECK(vmm_alloc(id, 6 * PAGE_SIZE, RW) == 2 * PAGE_SIZE);
    CHECK(table[7] == (VALID | RW | PFN_MASK));
    CHECK(vmm_write(id, 8 * PAGE_SIZE - 1, input, 1));
    CHECK(pmm_get_frame_addr(FRAME_COUNT - 1)[PAGE_SIZE - 1] == input[0]);
    CHECK(vmm_create() == UINT32_MAX);
    CHECK(vmm_alloc(id, 1, RW) == UINT64_MAX);
    CHECK(table[8] == 0);
    check_summaries();
    vmm_destroy(id);
    for(uint32_t i = RESERVED_FRAMES + 2; i < FRAME_COUNT - 6; i++){
        CHECK(pmm_free_frame(i));
    }
}

static void test_vmm_cycles(void){
    for(uint32_t i = 0; i < 512; i++){
        uint32_t id = vmm_create();
        CHECK(id == RESERVED_FRAMES);
        CHECK(vmm_alloc(id, (3 + i % 64) * PAGE_SIZE, RW) == PAGE_SIZE);
        CHECK(vmm_free(id, 2 * PAGE_SIZE, PAGE_SIZE));
        CHECK(vmm_alloc(id, 1, VMM_EXEC) == 2 * PAGE_SIZE);
        vmm_destroy(id);
        check_empty_pool();
    }
}

static void run_test(const char* name, void (*test)(void)){
    test();
    check_empty_pool();
    printf("[OK] %s\n", name);
}

int main(void){
    void* pool = mmap((void*)MEMORY_BASE, POOL_SIZE, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if(pool == MAP_FAILED){
        perror("mmap MM test pool");
        return EXIT_FAILURE;
    }
    CHECK(pool == (void*)MEMORY_BASE);
    for(size_t i = 0; i < sizeof(input); i++)   input[i] = (uint8_t)(i * 13 + 5);

    run_test("PMM initialization, reserved frames and reuse", test_pmm_init);
    run_test("PMM bitmap boundaries and exhaustion", test_pmm_exhaustion);
    run_test("VMM creation, dirty frames and invalid handles", test_vmm_create);
    run_test("VMM bounds, overflow and virtual exhaustion", test_vmm_bounds);
    run_test("VMM first fit and partial release", test_vmm_first_fit);
    run_test("VMM external fragmentation", test_vmm_fragmentation);
    run_test("VMM permissions and PTE layout", test_vmm_permissions);
    run_test("VMM address space isolation", test_vmm_isolation);
    run_test("VMM I/O across discontiguous frames", test_vmm_scattered_io);
    run_test("VMM atomic cross-page I/O", test_vmm_atomic_io);
    run_test("VMM rejection of reserved and free frames", test_vmm_invalid_frame);
    run_test("VMM physical exhaustion and rollback", test_vmm_rollback);
    run_test("VMM 512 create/allocate/free/destroy cycles", test_vmm_cycles);
    CHECK(munmap(pool, POOL_SIZE) == 0);
    return EXIT_SUCCESS;
}
