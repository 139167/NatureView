# NatureView · JS 版

用 Three.js 重写的场景，浏览器里跑。

```sh
cd web
python3 -m http.server 8123 --bind 127.0.0.1
```

打开 <http://127.0.0.1:8123/>。

## 现状

第一版是「海上列车」式的海面场景：渐变大积云天空、青绿到深蓝的海面（波浪位移 + 菲涅尔 + 太阳高光）、混凝土桥墩与木桥面、两节蓝白车厢沿桥移动、灯塔小岛、亮蓝雾。

`three.module.js` 来自 Three.js（MIT，见 `THREE-LICENSE.txt`）。

## 下一步

- 按参考项目继续对齐：烘培积云、海面浅滩透底、车厢造型与轨道；
- 把 `beyond-the-blue` 的色板与大气参数搬过来。
