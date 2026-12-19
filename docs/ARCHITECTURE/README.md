# 架构设计

此处为本项目的架构设计。

## 简单运行流程

```mermaid
flowchart LR
    ebpf["eBPF 模块"] --> engine["eBPF 解释引擎"] --> vm

    subgraph vm["VM 执行"]
        cpu["虚拟 CPU"]
        mm["内存管理（MM）"]
    end
```
## 组件设计
  - 解释引擎
  - cpu
  - [mm](mm.md)
