# NatureView for Minecraft — Roadmap

目标：一个连贯、确定、让人愿意停下来看的史诗自然世界。
不以 mod 数量或单独的画面滤镜为目标。

## 原则

- 每个 seed 只有一份权威自然状态；服务端模拟，客户端只读取/插值。
- 先有自动化测试，再信截图；先有世界，再谈 shader。
- 真实感 = 尺度 × 后果 × 时间。Shader 是放大器，不是地基。
- 锁定 Minecraft 26.4.1 + Fabric；一个 mod，内部按层分模块。

## M0 — 开发环境（已完成）

- Fabric 26.4.1：Loader 0.20.1 / API 0.170.1 / Loom 1.20.2 / Java 25。
- `./gradlew runClient` 已启动并进入新世界，`/seed` 可用。
- 截图：`docs/screenshots/m0-*.webp`。

## M1 — 自然状态心跳

- 纯 Java 的 `com.natureview.core`：20 Hz 固定 tick，seed 驱动。
- 最小字段：风矢量、云量、降水、温度、土壤湿度。
- canonical 序列化 → SHA-256 state hash。
- 服务端 tick 钩子 + `/nv state`；状态随存档持久化。
- JUnit：同 seed 同 tick 同 hash；不同 seed 不同；存档重载后接得上；与客户端帧率无关。
- 出口：`./gradlew test` 全绿；`/nv state` 有 seed/tick/hash；两次运行可对拍。

## M2 — 第一块能看的地（2 km × 2 km 样板）

- 先定世界高度：原版 384 格，还是自定义 dimension 高度。
- 把 NatureView 的高度场 / 侵蚀 / 河网搬进 Java worldgen；与 C++ 版用 golden vector 对拍。
- 一块连续的「海岸 → 河谷 → 雪线」地形：气候场决定雪线、植被带和雨影，而不是随机拼 biome。
- 接 Sodium + Iris + Distant Horizons + 一个 shader；设置 6 个固定观景点。
- 出口：6 观景点 × 3 个时刻的截图；有帧时间记录；能飞进去实看。

## M3 — 世界活起来

- 从海上推进的天气锋面、局地降水、云影、风。
- 雨 → 土壤变湿 → 溪流响应；雪线跟着温度走；季节变化。
- 声音从同一份自然状态派生。
- 出口：一段 60 秒可复现的「雨从海上来了」实机片段；可见效果与字段数值一致。

## M4 — 放大与生态

- 扩到 8–16 km 的连续大陆：流域尺度的水文、侵蚀、植被/生态分布。
- 性能、LOD、存档格式；可选：可解释/反事实查询层。
- 出口：长距离步行/飞行无接缝；达到目标帧率；seed 可复现。

## M5 — 打包与展示

- Fabric 整合包（Sodium / Iris / Distant Horizons）、文档、seed、截图、实机视频。
- 可选：公开发布或服务器。
