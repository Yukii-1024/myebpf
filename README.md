# myebpf

myebpf 是一个出于学习目的，使用 C 语言从零实现的轻量级 eBPF 运行时。

本项目尝试将操作系统内核中的部分设计思想与 eBPF 虚拟机相结合，自主实现内存管理、虚拟地址转换、指令解码与解释执行等核心机制，构建一个能够独立运行 eBPF 字节码的裸机运行环境。

目前仅在 Raspberry Pi 4B（AArch64）平台上进行实验。

## 项目特性

- 基于 eBPF ISA 实现的寄存器式虚拟机
- 独立的虚拟地址空间与软件分页机制
- 基于静态内存池的动态资源分配与回收
- 内存访问权限及越界检查
- 支持多虚拟机实例及内存隔离
- 支持 Clang/LLVM 生成的部分 eBPF 字节码
- 不依赖操作系统及宿主动态内存分配器

## 项目结构

- `include/` — 公共头文件
- `src/vm/` — 虚拟机实例及生命周期管理
- `src/mm/` — 内存管理（MM），包括物理内存管理器（PMM）和虚拟内存管理器（VMM）
- `src/cpu/` — 虚拟处理器及执行上下文
- `src/isa/` — 指令集定义、解码与指令实现
- `src/interpreter/` — 解释执行引擎
- `platform/` — 硬件平台适配及裸机启动
- `examples/` — eBPF 示例程序
- `tests/` — 单元测试与集成测试
- `docs/` — 设计文档

## 开发环境

| 项目 | 环境 |
| --- | --- |
| 开发语言 | C / AArch64 Assembly |
| 开发平台 | Arch Linux (x86_64) |
| 目标平台 | Raspberry Pi 4B (AArch64) |
| 编译工具链 | Clang / LLVM |
| 构建工具 | GNU Make |

## 内存管理模块验证

在项目根目录运行以下命令。两项检查均可独立执行，无需裸机启动代码。

```sh
make test-mm    # 在 Linux 上联合测试真实 PMM 和 VMM
make check-mm   # 交叉编译 AArch64 对象，合并后检查未解析符号
```

普通数据页复用时保留历史内容，存在跨 VM 残留数据泄露风险。接口约定、内存布局、测试方法和限制见 [MM 设计文档](docs/ARCHITECTURE/mm.md)。

## 开发进度

- [x] 总体架构设计
- [x] 内存管理子系统
- [ ] 虚拟 CPU
- [ ] eBPF 指令解码
- [ ] 解释执行引擎
- [ ] 虚拟机生命周期管理
- [ ] 裸机环境适配
- [ ] 测试与文档

## 参考资料

- [RFC 9669 — BPF Instruction Set Architecture](https://www.rfc-editor.org/rfc/rfc9669.html)
- [Linux Kernel BPF Documentation](https://docs.kernel.org/bpf/)
- [Linux Kernel Source](https://github.com/torvalds/linux/tree/master/kernel/bpf)
- [Raspberry Pi Documentation](https://www.raspberrypi.com/documentation/)

## 说明

本项目为个人学习与实验性质的项目，目前处于开发阶段。
项目特性为预期实现目标，仅计划支持部分 eBPF 指令集，暂不追求对 Linux eBPF 运行环境的完整兼容。
