内存管理（MM，Memory Management）
    外部：
        类似malloc的内存分配与回收
    内部：
        物理内存管理器（PMM，Physical Memory Manager）：物理内存 -> 可用的物理页框
        虚拟内存管理器（VMM，Virtual Memory Manager）：物理页框 -> VM 中连续的虚拟地址空间
