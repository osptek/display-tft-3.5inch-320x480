# 示例工程 / Sample Projects

本目录收录本规格屏幕的示例工程，每个子文件夹是一个独立工程，打开对应文件夹按其中的 README 编译即可。
这些工程是参考代码，引脚、背光、触摸等配置请按你的硬件修改；选用前请对照仓库首页各型号的驱动 IC 和接口确认。

This folder holds sample projects for this display spec. Each sub-folder is a standalone project — open it and follow its own README to build.
They are reference code; adjust pins, backlight, touch and other settings to your hardware. Before choosing one, check the driver IC and interface against the models listed on the repository home page.

| 例程 / Project | 平台 / Platform | 驱动 IC / Driver IC | 接口 / Interface | 说明 / Description |
|---|---|---|---|---|
| [`esp32p4-idf6_axs15231e-mipi-320x480_osptek-boot-anim_lvgl9`](./esp32p4-idf6_axs15231e-mipi-320x480_osptek-boot-anim_lvgl9/) | ESP32-P4 · ESP-IDF 6 | AXS15231E | MIPI | 开机动画+防撕裂+lvgl9 / Boot animation + anti-tearing + LVGL 9 |
| [`esp32p4-idf6_axs15231e-mipi-320x480_osptek-boot-anim_lvgl9_ppa`](./esp32p4-idf6_axs15231e-mipi-320x480_osptek-boot-anim_lvgl9_ppa/) | ESP32-P4 · ESP-IDF 6 | AXS15231E | MIPI | 开机动画 + LVGL 9 + PPA旋转屏幕 / Boot animation + LVGL 9 + PPA Screen Rotation |
| [`rk3506-buildroot-axs15231e-mipi-320x480`](./rk3506-buildroot-axs15231e-mipi-320x480/) | Rockchip RK3506 · Linux | AXS15231E | MIPI | 设备树与触摸驱动参考、I2C 触摸驱动添加指南 / Device tree and touch driver reference, I2C touch driver guide |

如有问题请联系技术支持。 / Contact technical support if you have questions.