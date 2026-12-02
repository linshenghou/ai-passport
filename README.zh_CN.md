**简体中文** · [English](README.md)

# POKE ROBOTICS

开机品牌标志显示 1.2 秒后，个人主页展示佩戴者的照片、姓名和品牌粉色（`#F7C9D7`）的官方横排「poke 破壳机器人」标志。短按确定键进入名片页，上方是 vCard 二维码，下方单独展示吉祥物原图。访客用支持 vCard 的手机相机离线扫码，即可将姓名和手机号存入通讯录。

刚克隆的源码可直接运行 `./tools/validate.sh --static`。构建完整固件还需准备本地机器人模型和渲染帧、从 POKE 官方标志 ZIP 生成的两个品牌文件，以及佩戴者的个人主页和联系人页面。

胸牌有上、下、确定三个功能键，另有一个独立的电源键控制开关机。

| 页面 | 按键 | 操作 |
| --- | --- | --- |
| 个人主页 | 短按确定键 | 显示联系人二维码 |
| 名片页或机器人页 | 短按确定键 | 返回个人主页 |
| 任意胸牌页面 | 短按下键 | 显示挥手的机器人 |
| 任意胸牌页面 | 短按上键 | 机器人比心一次，随后继续挥手 |
| 任意胸牌页面 | 双击上键 | 启动 PokeWalk |

个人主页静置 30 秒后调暗，佩戴时仍能看到姓名和照片。名片页静置 30 秒后调暗，两分钟后熄屏。调暗或熄屏后，第一次按键会恢复亮度。

## 随身宝可梦探索（PokeWalk）

开机默认显示胸牌。在任意胸牌页面双击上键进入游戏，第一次游玩时选择初始伙伴。游戏首页用上、下键选中 `Badge` 再按确定，或直接长按下键，即可保存进度并重启回胸牌。再次进入时继续之前的存档。在开场或选择初始伙伴时，也可以长按上键提前回胸牌。

首次构建会从 Luobata 的上游仓库获取固定版本 `e1986592c5cd`，在本地应用返回胸牌的适配补丁。游戏程序和素材随上游版本一起构建，相关素材署名见上游项目。[PokeWalk 源码](https://github.com/Luobata/ESP32-PokemonGo/tree/e1986592c5cd93ea40099098c381d0a8113ebb0a)

## 机器人动画

POKE 会双手一起招手，再左右轮流领挥。每只手在脸旁单独领挥两秒多。交接时两手会一起挥一小段，随后另一只手用约 1.7 秒缓缓降到胸前，肘部一直保持弯曲。镜头在正面附近放慢，能看到每只 Aipom 手上的拇指、食指和宽指片，随后拉远展示整机旋转。短按上键，镜头转到正面近景，两手用食指和拇指围出心形，一颗半透明的像素爱心从指尖之间舒展开来。透过哑光的品牌粉色心面可以看见手指，右下侧颜色稍深的阶梯边缘让爱心有了厚度。爱心先重后轻地跳动两下，随后随双手松开而淡出。机身和背景保持招手时的亮度。机身外观取自提供的 STEP，每条七轴臂和每只六关节手按 POKE v0.3.1 的 URDF 运动。

挥手每秒播放 12 帧，12 秒完成一圈。每张 160 × 216 的挥手画面分为上下两个裁去空白的区域。ESP32-C3 从 Flash 按需无损解码可见的 RGB565 像素，每条最多八行，每个打开的图像最多使用 2,560 字节的像素缓冲。比心使用 30 帧，定格时在 80 × 80 像素的局部播放心跳，再倒序回到招手姿势。两段动画共用同一正面起始姿势，角度读数与镜头的实际位置同步。

## 制作个人胸牌

将个人照片和吉祥物 PNG 原图放入 Git 已忽略的 `assets/private/poke_card/`。在本地将 `CONTACT_NAME` 设为胸牌上显示的姓名，将 `CONTACT_PHONE` 设为带 `+` 和国家码的国际手机号。个人主页的横排标志和固件中的标志蒙版都来自官方 RGB 标志 ZIP。在仓库根目录先生成两个品牌文件，再打包页面。

```sh
python3.12 -m venv build/poke-card-venv
build/poke-card-venv/bin/python -m pip install -r tools/poke_card/requirements.txt
build/poke-card-venv/bin/python tools/pack_poke_brand.py /path/to/POKE-logos.zip
build/poke-card-venv/bin/python tools/poke_card/pack.py \
  --photo assets/private/poke_card/portrait.jpg --name "$CONTACT_NAME" \
  --mascot assets/private/poke_card/mascot.png --phone "$CONTACT_PHONE"
```

`pack.py` 会生成固件使用的 `home.rgb565`、`contact.rgb565` 和各页的 PNG 预览。要使用已有的联系二维码，将 `--phone "$CONTACT_PHONE"` 换成 `--qr-image assets/private/poke_card/code.png`。可用 `--font` 指定字体，用 `--output` 指定输出目录。

## 通过 NFC 分享联系人

如需通过 NFC 分享同一位联系人的姓名和手机号，可运行以下命令。

```sh
python3 tools/poke_card/nfc.py --phone "$CONTACT_PHONE" --name "$CONTACT_NAME" --vcard-tag
```

胸牌内的 NTAG213 为无源 NFC 标签，需要单独写入。上述 NFC 命令会在 `build/poke-card/nfc/` 生成文件。使用支持 NFC 的手机或外部写入器写入一条 NDEF 消息，再读回核对。选 `phone.ndef` 可分享手机号，选 `contact.ndef` 可向支持 vCard 的手机分享联系人，同目录的 `contact.vcf` 也可作为文件导入。若写入器接受 Type 2 标签的用户区字节，对应的 `.tlv` 从第 4 页起写入。如有公开的个人主页，也可用 `python3 tools/poke_card/nfc.py --url "$CARD_URL"` 生成 HTTPS 链接记录。

## 构建与测试

原始 STEP、POKE 模型网格和渲染素材保存在本地。构建固件前需先生成两段动作的帧包。见[素材清单](assets/README.zh_CN.md#poke-robotics-动作素材)。

如需重新生成视图，请使用原始 STEP，以及包含固定修订的本地 robot-descriptions 仓库。[POKE 机器人模型](https://github.com/songshuguifish/robot-descriptions/tree/6c5338e3ad530884491a3e76c8324c8dc7121087/models/poke_v0_3_1_simplified)

```sh
mkdir -p assets/models/body1014
cp "/path/to/本体1014.stp" assets/models/body1014/body1014.stp
git -C "/path/to/robot-descriptions" archive 6c5338e3ad530884491a3e76c8324c8dc7121087 \
  models/poke_v0_3_1_simplified/poke_v0_3_1_simplified.urdf \
  models/poke_v0_3_1_simplified/assets/visual | tar -x -C assets/models/body1014 --strip-components 1
python3.12 -m venv build/body1014-venv
build/body1014-venv/bin/python -m pip install -r tools/body1014/requirements.txt
build/body1014-venv/bin/python tools/body1014/render.py
```

在项目目录下激活 ESP-IDF 5.5.3，运行完整检查。

```sh
./tools/validate.sh
```

检查会核对帧尺寸、哈希和边缘留白，运行主机测试，为 8 MB ESP32-C3 构建固件，并校验合并镜像 `build/FoloToy-AI-Passport-full.bin`。

## 桌面预览

固件构建安装好 LVGL 后，可以在电脑上运行同一份界面代码，从实际帧缓冲生成预览。导出 PNG 和 GIF 需要 Pillow。

```sh
cmake -S tools/turntable_preview -B build/turntable-host
cmake --build build/turntable-host --parallel
mkdir -p build/turntable-preview
build/turntable-host/turntable_preview build/turntable-preview
python3 tools/turntable_preview/export.py
```

打开 `build/turntable-preview/poke-robotics.gif` 可看到开机标志、个人主页和机器人动作。预览中的电量为模拟值。

## 烧录胸牌和游戏

完整检查通过后会输出 `build/pokewalk-bundles/` 下已校验的分段包目录。在已激活的 ESP-IDF 环境中，将 `BUNDLE` 设为该目录，将 `ESPPORT` 设为设备的 USB 串口，然后从仓库根目录运行以下命令。

```sh
python tools/pokewalk/check_bundle.py --verify "${BUNDLE:?}" &&
    (cd "$BUNDLE" && python -m esptool --chip esp32c3 --port "${ESPPORT:?}" write_flash @flash_args)
```

五个分段分别更新引导程序、分区表、胸牌、启动选择和游戏。在本项目的分区布局下，存档、Wi-Fi、身份和恢复区都会保留。只有当设备现有引导程序和分区表与此布局兼容、且已安装另一应用时，才可单独写入一个应用镜像。将合并镜像从 `0x0` 连续写入会覆盖中间的数据区。[烧录与存储数据](docs/development/engineering/firmware-layout.zh_CN.md#烧录与存储数据)

实机验收时，进入游戏选好伙伴，保存回胸牌，再进游戏确认伙伴仍在。
