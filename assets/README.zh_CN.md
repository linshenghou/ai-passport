<p align="right">
  <strong>简体中文</strong> · <a href="README.md">English</a>
</p>

# 资源目录（Assets）

本目录集中存放可复用的资源（字库、图片、音乐、电池参数等），按资源类型分子目录管理。每个资源放在其类型对应的子目录，并记录放置路径、命名方式、集成方式与来源/许可。二进制资源（字体、图片、音频）不属于纯 markdown 文档，请勿与文档混放。涉及版权/授权的资源需注明来源与许可。

## 字库（fonts）

可复用的字库文件与生成的字库源码放在 `fonts/`。

- 命名要能反映字族、字重、字级与格式。
- 记录来源、许可、字符范围、转换命令与目标放置路径。
- 添加字库前评估 Flash 与内部 RAM 影响；ESP32-C3 无 PSRAM。
- 不提交许可不允许分发的字库。

## 图片（images）

可复用的源图与生成的显示资产放在 `images/`。

| 文件 | 尺寸与格式 | 用途与来源 |
| --- | --- | --- |
| [`images/home.jpg`](images/home.jpg) | 3840 × 2160，JPEG | 嵌入中英文项目 README 的产品主图，突出 AI Passport 产品形象与开放、人人可创作的理念。 |
| [`images/readme-hardware-specs.png`](images/readme-hardware-specs.png) | 2172 × 724，PNG RGBA | 保留为可选技术参考图，不再用于首页主视觉。于 2026-09-17 使用内置图像生成工具为本仓库生成；已根据文档中的硬件能力契约核对图中的六项标签与参数。 |
| [`images/logo-wordmark.png`](images/logo-wordmark.png) | 1648 × 336，PNG RGBA | 从仓库原始 `images/logo.png` 中精确裁切并去除背景的黑色字标；用于中英文项目 README 的浅色主题。 |
| [`images/logo-wordmark-dark.png`](images/logo-wordmark-dark.png) | 1648 × 336，PNG RGBA | 提取字标的白色版本；README 使用 `<picture>` 在 GitHub 深色主题下显示。 |

- 使用描述性命名，并记录尺寸、像素格式、转换步骤与目标路径。
- 优先采用适合 240 × 320 RGB565 显示的格式，并纳入 Flash 与内部 RAM 考量。
- 许可允许时保留可编辑源文件，并记录来源与许可。
- 图片中不得包含设备二维码秘密、凭证或个人数据。

构建需要的两个本地品牌文件均来自 POKE 官方 RGB 标志 ZIP。`tools/pack_poke_brand.py` 生成用于个人主页的 `images/poke-card-lockup.png`（128 × 33，RGBA），并在仓库根目录的 `main/poke_brand_assets.c` 中写入页眉（47 × 24）和开机标志（144 × 114）的 LVGL A8 蒙版。[生成品牌素材及个人页面](../README.zh_CN.md#制作个人胸牌)

## POKE ROBOTICS 动作素材

| 本地文件 | 用途 |
| --- | --- |
| `models/body1014/body1014.stp` | 用户提供的 `本体1014.stp`，由 Siemens NX 导出为 STEP AP214。原文件为 81,750,585 字节，SHA-256 为 `2c678cf25f1ecb51281f50c00841e38e07024c39b071419abb1c1db693d18647`。 |
| `models/body1014/poke_v0_3_1_simplified/` | POKE 的手臂、Aipom 灵巧手 URDF 与外观 STL，取自 robot-descriptions 修订 `6c5338e3ad53`。 |
| `images/body1014/turntable.rgb565` | 12 秒挥手转台的 144 张完整参考图，每张 160 × 216 像素，用于主机逐像素验证。 |
| `images/body1014/turntable.tiles.rgb565`、`turntable.tiles.inc` | 构建时打包使用的挥手图像和每个矩形的尺寸、位置及数据偏移。上下两条图像分别裁去背景留白，再按原坐标显示。 |
| `images/body1014/heart.rgb565` | 从正面招手过渡到胸前比心、中央显出半透明像素爱心的 30 帧，共 2,073,600 字节。固件反向读取同一个帧包完成收手。 |
| `images/body1014/pulse.rgb565` | 半透明心跳与机身混合后的 22 帧局部画面，每帧 80 × 80 像素，格式为 RGB565。比心定格时每 50 毫秒在姿势图像的 (40, 84) 处显示一帧，共 281,600 字节。 |
| `images/body1014/azimuth.u16le` | 144 帧挥手画面各自对应的实际镜头角度，以小端 16 位整数存储，单位为度。 |
| `images/body1014/manifest.json` | 帧尺寸、镜头角度、像素格式，以及原文件、三个帧包和各帧的 SHA-256。 |

固件和桌面预览构建时都会运行 `tools/body1014/pack_strips.py`，从渲染好的 RGB565 输入在各自的构建目录生成 `turntable.strips.bin` 和图像描述表。当前三组动画的压缩包共 2,111,050 字节，含条带偏移表。每个八行条带均可独立解码，比心动作可按原顺序或倒序播放。

模型和渲染结果用于本地开发。用户未提供再分发许可，两个素材目录均由 Git 忽略。本地渲染和构建命令见分支说明。[POKE ROBOTICS](../README.zh_CN.md)

## 音乐与音效（music）

可复用的音乐与音效源码放在 `music/`。

- 记录来源、许可、采样率、位深、声道、转换命令与目标路径。
- 与当前 BSP 音频路径匹配时优先采用 16 kHz、16 位单声道 PCM。
- 嵌入音频前评估 Flash 与内部 RAM 成本；长录音应流式或分块。
- 无再分发许可不提交媒体文件。

## 电池参数（battery）

[`battery/wanli-500mah-profile2-xil40x-20261020.txt`](battery/wanli-500mah-profile2-xil40x-20261020.txt)
保存万锂新能源 500 mAh 电芯的 CW2017 参数（profile2、XIL40X、2026-10-20）。
该文件是项目提供的 `喜梨_智能工卡_万锂新能源500mAh_profile2_XIL40X_20261020.txt`
的原样副本，按维护者要求保留用于本次固件更新；原文件没有附带单独的许可说明。

格式为 80 行两位十六进制数字，每行一个字节，按寄存器顺序排列。
BSP 在 `components/bsp/src/bsp_battery.c` 中嵌入这 80 字节，主机检查会验证
源文件及数组内容完全一致。文本文件 SHA-256：
`7ea96eba4634f4495a37c25ffacd54c1deaa0693b162c892d671a2ba68460919`。
解码后 80 字节 SHA-256：
`fa7365671093ef449c5bdcfb4adb279e3d275f888109f50b6b2f21e9b96220d5`。
这是电量计参数，不是充电配置，也不能通用于所有 500 mAh 电芯；详见
[硬件指南](../docs/hardware-design/AI_HARDWARE_DEVELOPMENT_GUIDE.zh_CN.md#9-cw2017-电池计)。
