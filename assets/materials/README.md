# Material Assets

Source: [Poly Haven](https://polyhaven.com/)
License: [CC0](https://polyhaven.com/license)

Poly Haven assets are public-domain CC0. Attribution is not required.

## Selected Assets

| Runtime material | Poly Haven asset | Source files |
| --- | --- | --- |
| Grass | [Aerial Grass Rock](https://polyhaven.com/a/aerial_grass_rock) | `aerial_grass_rock_diff_1k.jpg`, `aerial_grass_rock_nor_gl_1k.jpg` |
| Rock | [Rocky Terrain](https://polyhaven.com/a/rocky_terrain) | `rocky_terrain_diff_1k.jpg`, `rocky_terrain_nor_gl_1k.jpg` |
| Bark | [Tree Bark 03](https://polyhaven.com/a/tree_bark_03) | `tree_bark_03_diff_1k.jpg`, `tree_bark_03_nor_gl_1k.jpg` |
| River gravel | [Pebble Ground 01](https://polyhaven.com/a/pebble_ground_01) | `pebble_ground_01_diff_1k.jpg`, `pebble_ground_01_nor_gl_1k.jpg` |

All runtime textures are 1024 x 1024.

## Runtime Conversion

Original JPEG files are retained in `source/`. Portable RGB24 PPM files in
`runtime/` avoid adding a JPEG decoder to the runtime.

Conversion command used:

```sh
ffmpeg -i source/<name>.jpg -pix_fmt rgb24 runtime/<name>.ppm
```

The renderer loads PPM directly. Normal maps use linear RGBA8 textures;
albedo maps use sRGB RGBA8 textures.

## Foliage sprites

| Runtime sprite | Poly Haven asset | Source |
| --- | --- | --- |
| `assets/foliage/grass_clump.rgba` | [Grass Medium 01](https://polyhaven.com/a/grass_medium_01) | `grass_medium_01_diff_1k.png` + `grass_medium_01_alpha_1k.png`, cropped to a single clump |

Sprites use the `NVRG` container (magic + width + height + top-down RGBA8) so the
runtime needs no PNG decoder. Transparent texels carry a dark green bleed colour
so mip levels never average the render background into the silhouette.
