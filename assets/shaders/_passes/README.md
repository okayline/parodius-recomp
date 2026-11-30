# Bundled smoothing shaders

Pixel-art upscaling shaders offered in the launcher (Settings, shader). They
are third-party files, copied unchanged from the libretro GLSL shader
collection (https://github.com/libretro/glsl-shaders, commit
a35069864b4bf30f8c8e740d57206543fb7e745e); only the presets'
pass paths were changed to point here. Each file keeps its own MIT license
notice:

| File | Author | License |
|---|---|---|
| xbr-lv2.glsl | Hyllian | MIT |
| omniscale.glsl | Lior Halphon | MIT |
| sharp-bilinear.glsl | Themaister | Public domain |
| adaptive-sharpen.glsl | bacondither | BSD 2-clause (notice in the file) |

xBRZ (xbrz-freescale.glsl) was considered and left out: besides Hyllian's
MIT code it contains Zenju's xBRZ code under the GPL-3.0, which does not mix
with this project's license.

The folder name starts with "_" so the launcher lists only the presets one
level up, not these pass files.
