# Rendering

本文档描述 macOS Metal 宿主当前的渲染管线、光照模型与内容契约。目标是让“看起来真实”这件事可被逐项修改和验证，而不是一次性调参。

## 1. 帧结构

每帧一个 `MTLCommandBuffer`，顺序固定：

```text
shadow pass       地形 + 树木 → 2048² 方向光深度图
main pass         sky（全屏三角形）
                  terrain chunks（可见块）
                  trees（实例化，两个原型）
                  grass（实例化草簇）
                  water（与地形共用 pipeline，waterSettings.x = 1）
post              SSAO（半分辨率）→ bloom 预过滤 → 水平/垂直模糊
composite         ACES tone mapping、SSAO、bloom、饱和度/对比度/暗角
```

中间目标：`RGBA16Float` HDR 颜色、`Depth32Float` 深度、`R8Unorm` 半分辨率 SSAO 与两级 bloom。最终写回 `BGRA8Unorm_sRGB` drawable。

水面在当前实现里仍由地形网格上的一条带状几何承担，和地形共用 `terrainFragment`，靠 `uniforms.settings.x` 分支区分。这是已知的过渡实现，独立水面网格在下一步。

## 2. 光照模型

所有光照集中在 `metal_shaders.hpp` 的四个函数里，渲染器不允许出现第二种太阳：

```text
sunRadiance(sunDirection, haze)   直接太阳：按大气质量做 RGB 消光，低角度自然变暖变暗
skyDome(ray, sunDir, daylight, cloud)  天空穹顶：天顶/地平线渐变 + 太阳前向散射 + 云层压暗
skyAmbient(normal, ...)           半球环境光：天空 + 地面反弹，按法线朝上程度混合
aerialPerspective(color, p, cam, ...)  大气透视：按高度指数衰减，颜色取同一视角方向的天空色
```

关键约束：

- 太阳颜色、天空颜色、远处雾色、水面反射的回退色必须来自同一 `sunDirection` 与同一 `skyDome`，否则天空与倒影会出现色温割裂；
- `skySettings.w`（daylight）与 `skySettings.z`（cloud）是唯一的光照包络，环境模型之外不得再引入“看起来很亮”的常数；
- 地形与树木的漫反射项都乘以同一 `sunRadiance`，阴影只调制直接光，不调制环境光。

## 3. 材质契约

| 项目 | 约定 |
| --- | --- |
| 运行格式 | RGB24 PPM（`assets/materials/runtime`），加载后展开为 RGBA8 |
| albedo | 以 `MTLPixelFormatRGBA8Unorm_sRGB` 上传，硬件解码到线性空间 |
| normal | 以 `MTLPixelFormatRGBA8Unorm` 上传，保持线性，shader 内 `*2-1` |
| mip | 每张材质生成完整 mip 链（blit encoder），sampler 使用 `mip_filter::linear` + `max_anisotropy(8)` |
| 路径 | 运行时解析：`NATUREVIEW_ASSET_DIR` → 可执行文件旁的 `assets/` → 编译期默认值 |
| 回退 | 任一 albedo 缺失时回退到 `generateMaterialTextures(seed)`，并在 stderr 告警 |

已知限制：地形法线贴图按世界 XZ 投影叠加，没有切线基；树皮法线作用在所有树干面上。这在远景可接受，近景需要补切线或改用三平面投影。

源资产为 Poly Haven CC0（见 `assets/materials/README.md`）。

## 4. 地形与侵蚀

- 世界为 6000 m × 6000 m、257² 高度网格，`sampleHeight` 为双线性插值；
- 渲染网格每块 500 m、每边 33 顶点（约 15.6 m 间距），顶点直接采样 `sampleHeight`；
- 生成后运行确定性液滴侵蚀（9 万滴、40 步、惯性与携沙参数固定），产生冲沟与脊线；
- 侵蚀结果与原始高度按“离河距离 75–210 m”做混合，河槽走廊保持原始几何，保证水面与岸线仍然对齐；
- 侵蚀由 seed 决定，同一 seed 的指纹稳定。

草与地形共享同一个表面定义：`terrainMeshHeightAt()` 复刻了网格的对角线三角化，草不会被放到“更平滑的插值高度”上。

## 5. 草地

- 以相机为中心生成半径 38 m 的草丛场，格距 0.45 m，密度由低频噪声调制，边缘渐隐；
- 每个实例是“三叶草簇”，顶点 shader 展开成 18 个顶点（每叶一个 quad），无顶点缓冲；
- 风摆由实例相位、风速与位置决定，逆光项 `backlight` 提供透射感；
- 接收方向光阴影（3×3 PCF），不投射阴影；
- 相机移动超过 2 m 时重建并上传实例缓冲，重建是确定性的。

## 6. 树木

- 森林不画几何体：每棵树是一张**相机朝向的 alpha 卡片**，在顶点着色器里用 `cameraRight/cameraUp` 展开；
- 三个变体来自 Poly Haven 的扫描冷杉（CC0），用 Blender Workbench 的 FLAT + TEXTURE 模式离线烘焙成带 alpha 的 PNG，再转成 `NVRG` 容器（magic + 宽高 + RGBA8）；
- 三棵树打包成 1536×1498 图集，实例的 `parameters.w` 选槽位，避免整片森林共用一张图；
- 透明像素写入深绿色而不是白色，防止 mip 平均把白底渗进轮廓；
- alpha 采样限制 `lod_clamp(0, 3.5)` 并使用 0.30 的阈值，否则远处的树会在 mip 平均后整棵消失；
- 阴影仍然由几何原型投射（近景细节原型 + 远景剪影），颜色通道才使用卡片。

## 7. 时间抗锯齿

- 每帧用 Halton(2,3) 给投影矩阵加亚像素抖动（相机参数之外，只改 clip 空间平移）；
- resolve pass 用当前深度重建世界位置，再用上一帧的 view-projection 重投影历史；
- 历史颜色被裁剪到当前帧 3×3 邻域内，抑制移动物体拖影；
- 混合系数 0.12，重投影越界或首帧时退化为当前帧；
- bloom 与 tone mapping 读取 resolve 后的缓冲；捕获模式关闭抖动，保证测试帧稳定。

## 8. 后处理

- SSAO：半分辨率、深度重建、在 bloom 之前合成；
- Bloom：阈值 1.55、软膝、半分辨率两级模糊，强度 0.24；
- Tone mapping：ACES 拟合曲线，颜色空间为线性 → 显示；
- 分级：曝光、饱和度、对比度、暗角、阴影染色，全部在 tone mapping 之后进入显示空间。

## 9. 捕获与验证

```sh
./build/natureview_metal --frames 2 --seconds 90 --time 17.2 \
  --width 960 --height 540 --mute --capture build/hero.ppm
```

- `--seconds` 预推进模拟，用于得到某个相机位置/天气；
- `--time` 覆盖起始太阳时（小时，可小数）；
- 捕获按物理像素写出 PPM（Retina 下为 2×）；
- 测试只做结构性检查（尺寸、颜色多样性、植被/天空占比），不构成画质回归。

## 10. 性能现状

在 MacBook Air M1（8 GB，7 核 GPU）、1920×1080 物理分辨率下：

| 项目 | 当前值 |
| --- | --- |
| 帧率 | 约 16–20 fps（含 TAA resolve） |
| 地形索引 | 886k |
| 树木实例 | 34.6k（颜色通道全部为 alpha 卡片，阴影通道用近景原型） |
| 草簇实例 | 37.5k（≈68 万顶点） |
| 阴影图 | 2048²，每棵树做 25 tap PCF |

瓶颈主要在树木与草地的顶点/片元吞吐，以及每帧 5×5 PCF。树木已按“相机走廊 420 m”分成细节原型与六边形剪影两级，远景不投射阴影；草地尚未做距离剔除。

## 11. 已知真实感差距

1. 树仍是“叠锥”原型，缺成林密度、林缘层次和叶片透光；
2. 地形缺少岩石、灌木、枯木等近景细节层，山坡质感偏“绒面”；
3. 水面仍是亮带，缺少岸滩过渡、真实波纹与反射层次；
4. 没有 TAA，运动时草叶与树叶会闪烁；
5. 云层是平面投影，靠近地平线仍会拉伸。

这些是按“画面收益 / 成本”排序的后续工作，优先于新特效。
