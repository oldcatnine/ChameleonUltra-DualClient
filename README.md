# ChameleonUltra DualClient

面向 Chameleon Ultra 的独立兼容固件。沿用上游蓝牙广播名 `ChameleonUltra`，提供 ChameleonUltra GUI 的原有设备协议和 Star 星助手的徽章管理协议。首个版本是开发预览，面向编译、协议验证与实机联调。

## 当前功能

- 固定广播名，可供两个客户端扫描。一个客户端断开后可由另一个连接。
- Star 星助手握手、8 条徽章记录、标签、排序、手动计数和 NFC URL 装载。
- 徽章库与标签存入独立的闪存记录。NFC URL 装载使用运行时缓冲区。

两款客户端的真机连接和 NFC 读取仍待验证。自动扫描计数、熄灯设置及旧固件存储迁移尚未实现。

## 下载与构建

在 [GitHub Releases](https://github.com/oldcatnine/ChameleonUltra-DualClient/releases) 获取源码包、Ultra 应用镜像和 SHA-256 校验文件。镜像 ZIP 包含应用 HEX 和 BIN。设备通过现有 Bootloader 进行 USB 或蓝牙 DFU 时，需要设备认可的签名包。

```sh
python tools/prepare_source.py
python tools/test_host.py
make -C build/upstream/firmware/application CURRENT_DEVICE_TYPE=ultra
```

仓库里的源码和补丁适用于固定的 ChameleonUltra v2.3.0 提交。准备脚本会检查上游提交和补丁是否匹配，再写入新建的构建目录。产物位于 `build/upstream/firmware/objects/`。工具链要求见[上游构建说明](https://github.com/RfidResearchGroup/ChameleonUltra/wiki/development)。

## 版本与许可

本项目以 `v0.1.0` 开始独立编号，版本记录见 [CHANGELOG.md](CHANGELOG.md)。应用协议保留上游 v2.3.0 版本，DFU 应用版本由签名发行包单独指定。

本仓库的源码和补丁采用 [GPL-3.0](LICENSE)，保留 [RfidResearchGroup/ChameleonUltra](https://github.com/RfidResearchGroup/ChameleonUltra) 的上游贡献与许可。构建使用上游所附 SDK 和其他第三方组件，各自的许可由上游源码提供。Star 星助手作为互操作对象，项目与其发布者独立。

如果这个项目对你有帮助，欢迎在 GitHub 点一颗 Star。
