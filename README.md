# NatureView

真实优先的实时自然景观运行时。当前阶段是 Option C：先构建不依赖 UE 或 Unity 的确定性自然核心，再接入自写图形宿主。

![金色时段的河谷](docs/images/hero.jpg)

*当前实际渲染帧（1920×1080，seed 139167，16:00）。这是进行中的画面，**尚未达到照片级**，差距与补齐路线见 [docs/status.md](docs/status.md)。*

## 当前进度

首个 M0 切片已包含：

- 确定性山地河谷与河流几何生成；
- 统一天气、风场、光照、河流流量与太阳状态；
- 贴近河岸、朝向河道的慢速相机路径；
- 20 Hz 固定步长自然模拟；
- 渲染、音频和相机共同读取的状态快照；
- 60 秒 headless 模拟工具；
- 从统一快照生成地形、河面与天空的软件预览；
- 生成分块地形与连续河面网格，并筛选相机可见地形块；
- macOS AppKit 窗口、Metal 网格上传、基础光照与实时相机；
- HDR 离屏渲染、解析天空、太阳光晕、曝光与 ACES tone mapping；
- 2048² 方向光深度阴影图与 3×3 PCF；
- 水面双尺度流动法线、天空反射、Fresnel、太阳闪烁与岸边泡沫；
- 纬度、夜间、云量与天气驱动的极光活动状态和多层 HDR 帘幕；
- 风、阵风、植被、河流与雨的统一声景参数映射和确定性 WAV 渲染；
- macOS AVAudioEngine 实时双声道输出与采样级参数平滑；
- Metal 场景和实时声景共用同一模拟、更新与退出生命周期；
- 针叶与宽叶混合森林、GPU 实例、统一风摆、树冠透光和树影；
- 半分辨率 HDR Bloom、film-like 色彩分级、暗角与方向性空气散射；
- 5×5 PCF 方向光软阴影和半分辨率屏幕空间环境光遮蔽；
- 当前帧不透明 HDR/深度驱动的河面屏幕空间反射与天空回退；
- 程序化云层、太阳散射和共享噪声规则的地表云影；
- 当前帧河床深度吸收、屏幕 UV 折射扰动与浅深水色过渡；
- 草、土壤、碎石、湿岸反光以及树干/针叶分层材质；
- 近河岸相机构图，使河水占据近景主画面；
- 低频林分密度、林窗和宽叶分枝，避免均匀标本式森林；
- alpha-tested 叶片卡片、树冠镂空和对应透明树影；
- **Poly Haven CC0 扫描材质**：草/岩/树皮 albedo + normal，sRGB/线性分离、mip 链与各向异性过滤；
- **物理化光照**：按大气消光计算的太阳颜色、半球天空环境光与地面反弹、高度衰减的大气透视；
- **可复现的时段控制**：`--time` 指定一天中的时刻，同时保留确定性环境模型；
- **实例化草地**：每束三叶草簇、风摆、逆光透射与阴影接收，并严格贴合地形网格三角形；
- **扫描冷杉林**：三棵 Poly Haven 冷杉离线烘焙成带 alpha 的图集，整片森林以相机朝向卡片渲染，带风摆、逆光与阴影；
- **TAA**：Halton 抖动 + 深度重投影 + 邻域裁剪，草叶与树卡的闪烁被压住；
- **按参考照片校准的曝光与配色**：以一张 CC BY 的河谷照片为基准，逐区域对齐天空、远坡、草甸与针叶；
- **水力侵蚀地形**：按 seed 确定性的液滴侵蚀生成冲沟与脊线，河槽走廊保持原始几何；
- 世界与模拟确定性自动测试。

当前不包含高密度森林 LOD、叶片透光与细枝动态、照片级岩石与灌木层、精确表面透射、局部平面反射回退、现场录音素材、空间声源与最终混音、完整球面极光大气散射、资源管线与桌面壁纸宿主。这些属于后续里程碑。

## 进展对比

![改前与改后](docs/images/progress.jpg)

*左：接入扫描材质之前的程序化地表。右：当前版本（物理光照、扫描材质、草簇、侵蚀地形、金色时段构图）。*

## Demo / 检验

一条命令生成全部演示产物：

```sh
./scripts/demo.sh
```

输出到 `build/demo/`：

| 产物 | 检验什么 |
| --- | --- |
| `hero.png` | 固定英雄帧（16:00、1080p、seed 139167） |
| `times-of-day.png` | 06:30 / 10:00 / 16:00 / 18:30 四个时段的天空与环境光 |
| `night.png` | 夜间极光（seed 22、23:00）：副极光帘幕、月光地形与发亮的水面 |
| `motion.mp4` | 4 秒运动片段（96 帧、960×540），用于检验 TAA、风摆与相机推进 |
| `sim.json` | 10 秒 deterministic 模拟输出 |
| `soundscape.wav` | 3 秒离线性声景 |

也可以单独跑：

```sh
# 实时窗口（关闭窗口退出；默认带实时声景）
./build-rel/natureview_metal

# 单帧
./build-rel/natureview_metal --frames 2 --seconds 90 --time 16.0 \
  --width 960 --height 540 --mute --capture build/hero.ppm

# 逐帧序列 + 视频
./build-rel/natureview_metal --capture-sequence 96 --seconds 90 --time 16.0 \
  --width 480 --height 270 --mute --sequence-prefix build/seq/frame-
ffmpeg -framerate 24 -i build/seq/frame-%04d.ppm -c:v libx264 -pix_fmt yuv420p build/motion.mp4

# headless 检查
./build-rel/naturecore_sim --seed 139167 --seconds 10 --fps 60
./build-rel/nature_preview_cli --seed 139167 --seconds 20 \
  --width 640 --height 360 --output build/preview.ppm
ctest --test-dir build-rel --output-on-failure
```

![时段对照](docs/media/times-of-day.jpg)

*06:30 / 10:00 / 16:00 / 18:30 四个时段。18:30 的天空偏灰，是因为相机朝向低太阳，这也是英雄帧固定在 16:00 的原因。*

![夜间极光](docs/media/night.jpg)

*夜间：seed 22、23:00。太阳落到地平线以下后直接光归零，剩余照明来自月光环境与极光。*

## 构建

需要 CMake 3.24 以上和支持 C++20 的编译器：

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

运行 60 秒模拟：

```sh
./build/naturecore_sim --seed 139167 --seconds 60 --fps 60
```

输出为 JSON。同一构建中的相同 seed、时长和固定 tick 应产生相同世界指纹与最终状态指纹。

生成 60 秒位置的软件预览：

```sh
./build/nature_preview_cli --seed 139167 --seconds 60 \
  --width 960 --height 540 --output build/nature-preview.ppm
```

软件预览只用于验证世界与相机数据。它不追求电影级画质，也不是最终渲染器。

预览 CLI 同时输出渲染场景统计，包括地形块、可见块、顶点、三角形和场景指纹。

渲染 5 秒离线声景：

```sh
./build/soundscape_render --seed 139167 --seconds 60 \
  --duration 5 --output build/nature-soundscape.wav
```

离线声景是程序化占位音频，只验证风雨河流映射与确定性；最终产品使用授权现场录音和实时空间混音。

播放实时 Mac 声景：

```sh
./build/natureview_audio_demo --seed 139167 --seconds 60 --play-seconds 3
```

音频回调持续读取原子化的 Soundscape 参数，并在采样级平滑，避免天气变化时音量跳变。
`natureview_metal` 默认同时播放实时声景；截图和自动测试使用 `--mute`。

### Windows D3D12

Windows 构建会额外生成 `natureview_dx12_probe`。该探针只验证 DXGI 与 D3D12 设备初始化，优先选择硬件适配器，失败时回退 WARP。

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\natureview_dx12_probe.exe
```

`.github/workflows/windows.yml` 会在 GitHub Windows runner 上编译并执行全部测试。

### macOS Metal

macOS 构建会生成 `natureview_metal`。当前版本显示带程序化地表细节的基础地形与河面：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
./build/natureview_metal --smoke --frames 3 --width 960 --height 540
```

不带 `--frames` 时窗口持续运行，关闭窗口退出。`.github/workflows/macos.yml` 会执行 Metal smoke 测试。当前 shader 在运行时编译；正式管线后续改用预编译 metallib。

捕获视频渲染器的实际像素：

```sh
./build/natureview_metal --frames 2 --seconds 90 \
  --time 16.0 --width 960 --height 540 --mute \
  --capture build/hero.ppm
```

`--time HOURS` 固定一天中的时刻（0–24，可带小数），用于复现某个光照时段；不传时沿用 seed 推导的起始太阳时。捕获文件会由结构化 PPM 测试检查尺寸、颜色变化、植被和天空/水面区域。

捕获尺寸使用物理像素；Retina 屏幕会按 backing scale 放大。

![金色时段细节](docs/images/hero-detail.jpg)

*近景草簇、湿润河岸与远山大气透视（同一帧局部裁切）。*

夜间极光验证：

```sh
./build-rel/natureview_metal --seed 22 --frames 2 --seconds 60 --time 23.0 \
  --width 960 --height 540 --mute --capture build/night.ppm
```

## 结构

```text
include/nature/core/   公共核心接口（世界、环境、相机、模拟）
include/nature/render/ 渲染场景、植被、草、材质资产
src/                  世界生成、侵蚀、环境模型、相机与模拟
src/platform/macos/   Metal 宿主、shader、音频后端
tools/                 headless 验证工具
tests/                 确定性、连续性与捕获测试
docs/                  架构与渲染管线文档
docs/images/           README 与文档使用的渲染插图
```

## 文档

- [docs/architecture.md](docs/architecture.md)：边界、不变量与当前范围；
- [docs/rendering.md](docs/rendering.md)：渲染管线、光照模型、材质契约、草地与侵蚀管线；
- [docs/look.md](docs/look.md)：参考照片、采样方法与颜色校准记录；
- [docs/status.md](docs/status.md)：当前到达的位置、与照片级的差距，以及补齐路线；
- [assets/materials/README.md](assets/materials/README.md)：扫描材质的来源、许可与转换流程。

## 下一里程碑

真实感优先，按“画面收益 / 成本”排序：

1. **森林质量**：低模/卡片 LOD、成林密度、树冠轮廓与林缘层次；
2. **水面**：独立水面网格、岸滩渐变、深度吸收与太阳闪烁重做；
3. **图像形成**：TAA（消除草叶与树叶闪烁）、胶片级曝光与调色、镜头级细节；
4. **地面细节**：岩石、灌木、枯木与碎石层，打破“平坦地毯”感；
5. **性能**：植被剔除与 LOD，1080p 稳定 60 fps（当前 M1 Air 约 20 fps）；
6. **壁纸宿主**：长期运行、功耗与多显示器支持。
