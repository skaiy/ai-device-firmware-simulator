# AI Device Firmware Simulator

面向 AI 智能硬件的设备级固件仿真与回归测试平台。

当前适配 SenseCAP Watcher，后续通过设备适配器扩展更多 ESP32/AI 设备。
项目重点不是通用电路拖拽，而是让真实固件、板级外设模型、UI、串口和自动化
测试可以在本地 macOS 工作流中联动。

## 项目组成

- [macOS App 构建配置](CMakeLists.txt)，双击生成的 `.app` 即可启动，不打开控制台。
- [`bin/sensecap-simctl`](bin/sensecap-simctl)，通过 Unix socket 控制运行中的模拟器。
- [`assets/`](assets/)，场景、固件路径和后续测试资源的统一登记位置。
- [`main.c`](main.c)，LVGL/SDL UI 和控制协议入口。
- [`tools/sensecap_simctl.py`](tools/sensecap_simctl.py)，CLI 和 QEMU 固件控制器。

## 许可

本项目采用双重许可：

- 社区使用：[`LICENSE`](LICENSE)
- 商业闭源集成、内部部署和 SaaS：需要与版权持有人签署商业授权，
  参考 [`LICENSE-COMMERCIAL-DRAFT.md`](LICENSE-COMMERCIAL-DRAFT.md)

版权主体：刁国亮（Diao Guoliang）。

贡献者必须先接受 [`CLA.md`](CLA.md)，以便项目同时维护 AGPLv3 和商业授权版本。
GitHub CLA Assistant 与 GitLab 接入说明见
[`docs/CLA-GITHUB.md`](docs/CLA-GITHUB.md) 和
[`docs/CLA-GITLAB.md`](docs/CLA-GITLAB.md)。

## 构建 macOS App

```sh
cd /Users/tianai/Desktop/03.skaiy项目/02.AI硬件助手/SenseCAP_WatcherSimulator
cmake -S . -B build -G Ninja
cmake --build build -j2
open build/SenseCAPWatcherSimulator.app
```

直接启动 `.app` 不会打开终端窗口。

## CLI

```sh
bin/sensecap-simctl start
bin/sensecap-simctl status
bin/sensecap-simctl refresh
bin/sensecap-simctl screenshot /tmp/sensecap-sim.bmp
bin/sensecap-simctl scenario list
bin/sensecap-simctl scenario load assets/scenarios/default.json
bin/sensecap-simctl stop
```

默认场景文件：
[`assets/scenarios/default.json`](assets/scenarios/default.json)。

## ESP32-S3 固件

ESP-IDF QEMU 可以真实执行 ESP32-S3 CPU 固件，但当前 QEMU 不包含 SenseCAP
Watcher 的 LCD、SPD2010、摄像头和音频板级模型。因此 QEMU 固件进程与 LVGL
圆屏窗口先保持为两个可控后端，后续可通过串口、显示帧或专用测试协议连接。

准备 QEMU：

```sh
source ../共享框架/esp-idf-v6.0.2/export.sh
python "$IDF_PATH/tools/idf_tools.py" install qemu-xtensa
```

加载并刷新真实构建产物：

```sh
bin/sensecap-simctl firmware load \
  ../SenseCAP_WatcherAI应用开发/source/build/merged-binary.bin
bin/sensecap-simctl firmware refresh \
  ../SenseCAP_WatcherAI应用开发/source/build/merged-binary.bin
bin/sensecap-simctl firmware stop
```

`firmware load` 会把镜像登记到 UI 控制面，同时启动 ESP32-S3 QEMU。
`firmware refresh` 会停止旧 QEMU，再启动新镜像。QEMU 日志保存在：

```text
~/Library/Application Support/SenseCAP Watcher Simulator/qemu.log
```
