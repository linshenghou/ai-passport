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

## Taku 旋转档案

Taku 源素材和渲染衍生文件仅保留在本地。整个 `assets/models/taku/` 与
`assets/images/taku/` 目录均排除出 Git；公开分支仅包含工具及来源网址／校验值元数据。

| 素材 | 格式与用途 |
| --- | --- |
| `models/taku/body.glb` | 原始 Draco 压缩模型，由 Dyna 的 Base64 响应解码，共 1,445,136 字节。 |
| `models/taku/kinematics.json` · `trajectory.json` | 官方连杆层级与默认关节姿态。 |
| [`tools/taku/sources.json`](../tools/taku/sources.json) | 公开的来源网址、源文件哈希、获取日期与许可说明，不含模型或姿态内容。 |
| `images/taku/turntable.rgb565` | 72 张不透明的 160 × 216 图片，RGB565 小端、逐行排列，每帧 69,120 字节，总计 4,976,640 字节，嵌入应用只读 Flash。 |
| `images/taku/manifest.json` | 尺寸、角度与帧号约定、源文件与帧哈希、渲染配置及浏览器版本。 |
| `images/taku/front.png` | 同一管线生成的正面参考图。 |

来源：[Dyna 的 Taku 介绍](https://www.dyna.co/dyna-2.1)、
[模型](https://www.dyna.co/assets/we/dvt1_body.glb.txt)、
[关节层级](https://www.dyna.co/assets/we/dvt1_kin.json)和
[默认姿态](https://www.dyna.co/assets/we/damping_traj.json)。
未发现专门的模型再分发许可。模型及渲染衍生图仍保留上游权利，
本仓库的 MIT 许可不能证明这些素材也采用该许可。

渲染器按官方关节和默认姿态组装模型，再沿用官网查看器的白色机身、浅色面罩、
银灰关节外壳、深色轮胎／夹爪细节及双眼贴花形状。
以官方 [Taku 渲染图](https://www.dyna.co/assets/research/we-ingredients-taku-render.png)为视觉参考，
通过中性灯光保留白色观感。
固定正交相机容纳所有角度，3 倍超采样后量化为 RGB565。
背景 `#080A0D` 量化为 `0x0841`。帧 0／18／36／54 分别是正面／侧面／背面／另一侧，
每步 5 度。原始 GLB 不包含内嵌动画片段。

在获准的本地使用范围内，使用 Node.js 20+ 和本机 Chrome／Chromium 下载并重新生成：

```sh
cd tools/taku
npm ci
npm run fetch-assets
npm run render
npm run verify
```

可用 `CHROME_PATH` 指定浏览器路径。依赖版本锁定在 `tools/taku/package-lock.json`，
清单记录实际浏览器版本。浏览器或 GPU 变化可能改变像素哈希，重新生成后应检查多视角拼图并重跑检查。
PNG／GIF 预览输出到 `build/taku-preview/`。
本地素材齐全时，静态检查无需 Node.js 即可核对二进制尺寸、源文件／帧哈希、
固件尺寸约定、帧差异及清晰边缘。全部素材缺失时静态检查会明确跳过素材测试；
素材不完整则报错。固件检查始终要求本地素材齐全。
参见[应用说明](../README.zh_CN.md)。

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
