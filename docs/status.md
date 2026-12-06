# Status

目标是一张**照片级**的固定英雄镜头。本文记录当前实际到达的位置、可复现的证据，以及距离照片级还差什么。

## 验收画面

```sh
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel --parallel
./build-rel/natureview_metal --frames 2 --seconds 90 --time 16.0 \
  --width 960 --height 540 --mute --capture build/hero.ppm
```

对应 `docs/images/hero.jpg`。参考照片与采样方法见 [look.md](look.md)。

## 已实现

- 确定性世界、天气、20 Hz 模拟与统一快照；
- Metal 渲染：HDR、方向光阴影、SSAO、Bloom、ACES、TAA；
- 物理化太阳与天空环境光、高度衰减的大气透视；
- Poly Haven 扫描材质（sRGB/线性分离、mip、各向异性）；
- 水力侵蚀地形，1024 阴影图 + 3×3 PCF；
- 三变体扫描冷杉 atlas 的 billboard 森林 + 1.1 万株林下灌木；
- 贴合地形网格的 9 万簇实例化草甸；
- 深度吸收 + 当前帧 SSR 的河面，砾石河岸；
- 按参考照片校准的曝光、天空与草甸配色（见 [look.md](look.md)）。

## 结论

**没有达到照片级。** 当前是"可信的实时自然场景"，不是"看起来像照片"。

三个决定性的差距，按影响排序：

1. **植被是卡片，不是体积。**
   整片森林是 2D 面向相机的剪影。它解决了"树是圆锥"的问题，但没有视差、没有自遮挡、没有树冠结构；远看是纹理，近看是纸片。真实感在这里被封顶。

2. **地形是高度场，不是山体。**
   6 km 世界、257² 高度网格（23 m）、15.6 m 渲染网格。侵蚀在 23 m 尺度上给了冲沟，但没有岩层、断崖、碎石坡与微地形。远山的"笔触感"来自法线细节而不是真实几何。

3. **光照是单光源近似。**
   一个方向光 + 解析天空，没有 IBL、没有间接反弹、环境遮蔽只在后处理里。材质只有 albedo + normal，没有粗糙度、AO、多尺度细节。真实照片的色彩层次主要来自这些项。

次要差距：水面没有波动模拟与破碎泡沫；没有景深/运动模糊；1 080p GPU 约 24 ms（22 fps），离壁纸可用的 60 fps 还有距离。

## 要到照片级，需要什么

按"收益 / 成本"排序，都是资产与光照层面的工作：

1. **真实植被资产**：带 LOD 的摄影测量树（几何或高质量多平面卡片）、alpha 草卡、灌木、倒木、岩石；
2. **地形升级**：近景 1–2 m 高度场 + clipmap、4 m 尺度侵蚀、岩层与碎石层；
3. **PBR 材质**：albedo/normal/roughness/AO、三平面投影、多尺度细节纹理；
4. **IBL 与间接光**：HDRI 天空 + SH 环境光、屏幕空间 GI 或光照探针；
5. **水面**：波动方程或流场驱动的法线、深度正确的折射与岸线泡沫；
6. **性能**：植被剔除与 LOD、半分辨率效果链，目标 1 080p 60 fps。

这些不是调参能解决的，属于"换内容管线 + 换光照模型"的量级。

## 可复现的证据

```sh
# GPU 帧时间
./build-rel/natureview_metal --frames 60 --time 16.0 --mute \
  --width 960 --height 540 | grep gpu_frame_ms

# 区域颜色
ffmpeg -y -i build/hero.ppm -f rawvideo -pix_fmt rgb24 /tmp/frame.raw
```

性能测量结果与颜色对比表分别在 [look.md](look.md) 与本文中记录；每次修改 look 后应重新采样复核。
