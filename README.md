# 校园配送调度台

数据结构课程设计作业三。用一张包含 12 个地点和 19 条道路的虚构校园图，模拟接单、派单、道路封闭、改派、送达和历史回放。程序和演示可完全离线运行。

## 运行

需要 macOS 或 Linux、C++17 编译器与 Make。测试另用 Python 3 标准库。

```sh
make test
DEMO="$(mktemp -d)"
./build/campus-dispatch data/campus.map "$DEMO/dispatch.journal" < data/demo.txt
printf 'summary\n' | ./build/campus-dispatch data/campus.map "$DEMO/dispatch.journal"
```

无参数时读取 `data/campus.map`，写入 `dispatch.journal`。自定义地图先声明 `node NAME`，再以 `road A B MINUTES` 声明双向道路。地点、订单和配送员采用 ASCII 字母、数字、下划线或连字符，实验中使用分钟权重。

| 功能 | 命令 |
| --- | --- |
| 入队及查询 | `new RX-17 Depot DormEast 3`、`find RX-17` |
| 指派和履约 | `dispatch Mei`、`reroute RX-17`、`deliver RX-17`、`cancel RX-17` |
| 封路和寻路 | `close Clinic DormEast`、`open Clinic DormEast`、`route Depot DormEast` |
| 可达范围与看板 | `reach Depot`、`list [priority|eta|id]`、`summary` |
| 历史 | `history`、`undo`、`redo` |

优先级从 3 到 1。每级保持先入先出，暂时无路可走的订单留在原位置，由后续可达订单先派出。每名配送员最多接一单。若已指派路线被封闭，系统标记为 BLOCKED，拒绝结单，直到重算路线或道路恢复。

## 实现与边界

| 数据结构或算法 | 代码中的用途 |
| --- | --- |
| 双向链表队列 | 分级派单，遍历中的队列项可常数时间删除；指定订单取消最坏需扫描该级 |
| 栈 | 已应用事件与可重做事件各一个 LIFO 容器；写入新事件清空重做栈 |
| AVL 树及查找 | 用订单 ID 定位向量记录；旋转维持对数树高 |
| 邻接表、最小堆和 Dijkstra | 处理正权道路，返回分钟权重和完整路径 |
| BFS 队列 | 求给定地点的可达范围 |
| 稳定归并排序 | 优先级、已分配路线的 ETA 或 ID 看板，同键保留入队顺序 |

每次提交先在候选状态上执行，成功后把两个栈以临时文件替换写入，再切换内存状态。一个进程持有日志锁；重启时校验地图指纹和事件序列并重新构建索引。命令错误不会写入日志。它以全量重放换取简单且可审计的撤销和恢复，规模上限是 10,000 条事件；另一份地图需使用新日志。模型以订单起点重规划，分钟表示静态估计，当前实现不追踪骑手实时位置。

## 交付

- [实验报告](docs/实验报告.docx)
- [讲解视频](docs/讲解视频.mp4)
- [课程作业说明](https://my.feishu.cn/wiki/XeKzwk21aiMKdGkO5BqcKCuLnyd)
