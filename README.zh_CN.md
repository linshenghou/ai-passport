**简体中文** · [English](README.md)

# Taku 旋转档案

将 AI Passport 变成口袋里的机器人档案：白色机身、浅色面罩和银灰关节外壳的 Taku
在深色工程展示区中旋转，搭配深蓝黑色页眉与底部视角栏、白色及淡蓝色文字，
以及视角标记、角度读数和电量状态。
本分支开机直接进入应用。

## 操作

- 开机自动循环播放 360 度旋转动画。
- 短按 **确定键** 暂停或继续。
- 短按 **上键／下键** 选择前一个或后一个固定视角，同时暂停。
- 长按 **确定键** 回到正面并继续播放。

双击上／下键移动两个视角，双击确定键切换一次播放状态。
暂停后无操作 30 秒调暗背光，2 分钟后关闭背光。首次按键只恢复亮度，不改变视角。
这仅关闭屏幕显示，MCU 不进入深度睡眠。

屏幕使用英文标签。`CONTROL / 100 Hz` 标注 Taku 全身控制器的输出频率，
`MODEL / DYNA-2` 标注其世界动作模型，来源为
[Dyna 官方介绍](https://www.dyna.co/dyna-2.1)第 2.2 节。
100 Hz 是机器人控制器的输出频率，不是 AI Passport 动画帧率；Dyna-2 指动作模型，
不是工作流编排器，也不是整个 Dyna-2.1 系统的名称。

## 渲染与资源

电脑负责组装和渲染模型。ESP32-C3 从应用 Flash 读取 72 张打包的 RGB565 图片，
无需载入 GLB，也不在 RAM 中保存整段动画。每张图片为 160 × 216 像素，
帧序列共 4,976,640 字节，每帧旋转 5 度，目标每秒 12 帧、每 6 秒转一圈。

应用复用开发板的 LVGL 分块绘图缓冲区。实际帧率、显示质量和耗电仍需在设备上测量。
保留默认的 NVS／PHY／factory 分区布局。应用不依赖 Wi-Fi、蓝牙、音频播放或持久化设置。

素材来源和重新生成方式见[素材清单](assets/README.zh_CN.md#taku-旋转档案)。
第三方 Taku 模型及其渲染衍生图仍保留上游权利；下载文件未附带单独的模型再分发许可。

## 构建与测试

公开分支仅包含应用代码、文档和素材工具。Taku 原始模型、关节／姿态数据、
渲染图片、动画帧及生成的固件均保留在本地，并已排除出 Git。
全新克隆不包含编译 Taku 固件所需的素材。

在获准的本地使用范围内，先安装 **Node.js 20+** 和 Chrome／Chromium
（必要时用 `CHROME_PATH` 指定浏览器），再准备素材：

```sh
npm --prefix tools/taku ci
npm --prefix tools/taku run fetch-assets
npm --prefix tools/taku run render
npm --prefix tools/taku run verify
```

下载步骤会核对固定的源文件哈希，仅在显式调用时执行；构建和 CI 不会自动下载素材。
已有的本地素材可以直接复用，无需重新下载或渲染。

激活 **ESP-IDF 5.5.3**，然后运行：

```sh
./tools/validate.sh --static
./tools/validate.sh
```

完整检查包括应用状态测试、保留的 BSP 测试、固件编译、合并镜像校验和匹配调试符号的归档。
产物为 `build/FoloToy-AI-Passport-full.bin`。
静态检查可在仅含源码的克隆中运行；全部素材缺失时，素材测试会明确报告跳过。
素材不完整或校验失败时仍会报错。完整检查和固件检查必须使用本地素材；
输出固件包含模型渲染帧，不属于本次公开上传的源码内容。

若要在电脑上检查真实 LVGL 界面，可使用固件构建已安装的固定版本 LVGL 源码，
或传入 `-DTAKU_LVGL_SOURCE=/path/to/lvgl-9.5.0`：

```sh
cmake -S tools/taku_preview -B build/taku-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/taku-host --parallel
mkdir -p build/taku-preview
build/taku-host/taku_preview build/taku-preview
python3 tools/taku_preview/export.py
```

最后一步需要 Pillow，生成 `build/taku-preview/taku-ui.gif` 和 PNG。
截图使用实际界面源码、字体、RGB565 解码器及屏幕圆角几何；示例电量仅用于展示。

烧录需要明确授权。合并镜像写入 `0x0`，可能重置已存数据，详见[烧录策略](docs/development/engineering/firmware-layout.zh_CN.md#烧录与存储数据)。
构建通过不等于硬件验收通过。

实机需检查完整旋转及循环衔接、正面／侧面／背面切换、暂停与继续、唤醒操作、
电量不可用时的降级、屏幕圆角裁切，以及反复按键和动画播放时的内存稳定性。

开发规则：[AGENTS.zh_CN.md](AGENTS.zh_CN.md)。硬件与 BSP 参考：[文档索引](docs/README.zh_CN.md)。
