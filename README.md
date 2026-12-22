# Air75 × Odyssey G95NC

按 NuPhy Air75 V3 的 **Fn + 1、2、3** 切换蓝牙通道，三星 Odyssey Neo G9 G95NC 也会切换到相应电脑。也可以从 Mac 菜单栏或 Windows 通知区域手动选择输入源。

[下载 macOS 版](https://github.com/jasminethurder/air75-g95nc/releases/latest/download/G95NC-macOS.zip) · [下载 Windows 版](https://github.com/jasminethurder/air75-g95nc/releases/latest/download/G95NC.exe) · [版本说明](https://github.com/jasminethurder/air75-g95nc/releases/latest)

<img src="docs/menu.png" width="326" alt="Mac 菜单中可以选择三台电脑、开关蓝牙联动和检查更新">

| 键盘通道 | 电脑 | 显示器接口 | DDC/CI 输入值 |
|---|---|---|---|
| Fn + 1 | Mac 1 | HDMI 2 | 0x12 |
| Fn + 2 | Mac 2 | DisplayPort | 0x0F |
| Fn + 3 | Windows | HDMI 3 | 0x32 |

程序按上表固定映射。适用于单画面模式的 G95NC。Mac 使用 macOS 13 或更新版本，包含 Apple 芯片及 Intel 构建。Windows 使用 64 位 Windows 10 或 11（x64）。程序没有 Apple 公证或 Windows 发布者证书，首次使用时系统可能提醒检查来源。

## 两种切换方式

| 操作 | 效果 |
|---|---|
| Air75 V3 上短按 Fn + 1 / 2 / 3 | 键盘连接目标电脑，显示器随之切换 |
| Mac 上按 Control + Option + 1 / 2 / 3 | 当前 Mac 直接切换显示器，键盘连接不变 |
| Windows 上按 Ctrl + Alt + 1 / 2 / 3 | 当前 Windows 电脑直接切换显示器，键盘连接不变 |

Air75 V3 的原生蓝牙切换由键盘固件处理。原电脑通常只收到断开通知，无法知道按的是哪一个数字。如果希望先切画面，可以先按直切快捷键，再按 Fn + 相同数字把键盘也切过去。数字使用主键区。快捷键默认开启，可在菜单中独立关闭。如果常用软件、旁白或 AltGr 输入与它冲突，请关闭这个选项。

菜单的“上次发出指令”显示本机开始处理请求到显示器写入接口返回的时间。它不包含键盘固件、蓝牙重连、系统上报连接之前的等待，也不代表显示器已经完成切换。如果新电脑的端口不接受 DDC/CI，发出指令的可能是原电脑。

## 首次设置

1. 把三个蓝牙通道分别配对到表中的电脑。让电脑保持唤醒，连接到允许互访的同一可信 IPv4 局域网。在各台电脑解压并运行对应程序。请放在当前用户可写的文件夹里。
2. 公共下载不含配对文件。在第一台 Mac 点 **配对 → 创建新配对**，访达会显示新生成的 `Air75.key`。将这一个文件私下复制给另外两台电脑。已有配对文件时请直接使用它。
3. 第二台 Mac 点 **配对 → 导入已有文件**。Windows 在第一次运行前将 `Air75.key` 放到 `G95NC.exe` 旁边。已打开时先退出再启动。
4. 让三个应用保持运行，开启 **跟随 Air75 V3 蓝牙切换**。如系统提示网络权限，请允许可信局域网通信。Windows 防火墙只需对专用网络允许此程序。无需设置公网端口转发。
5. 短按另一通道的 Fn + 数字。初次启动会记录当前连接，重复按已连接的通道不会触发。键盘从休眠恢复或重新连接也可能触发切换。

配对文件只需导入一次。Mac 保存到 `~/Library/Application Support/Air75-G95NC/Air75.key`，Windows 保存到 `%LOCALAPPDATA%\Air75-G95NC\Air75.key`。不要公开这个文件或带有个人配对信息的旧安装包。要更换配对组，请先退出程序并备份原配对文件，再让三台电脑使用同一个新文件。

## 更新

从 1.2.0 起，每台电脑可以在菜单中点击 **一键更新**。程序只在点击时请求 GitHub Releases，先验证发布清单的 P-256 签名，再核对安装包的 SHA-256 摘要。通过检查且版本号更高才会替换当前程序并重新启动，配对文件单独保存。Windows 会保留旧程序的 `.prev` 副本，确认新版正常后可删除。

1.1 没有内置更新入口，首次迁移需退出旧版并打开新版。请一次升级整组电脑，尤其是负责从 HDMI 3 切出的 Windows 电脑。

## 工作原理

键盘在内部选择蓝牙通道。蓝牙联动只检测 Air75 V3 的连接状态。直切快捷键通过操作系统注册这三个组合键，不收集其他键入内容。macOS 使用 IOKit 设备通知，Windows 使用 WinRT DeviceWatcher，另有低频复查。网络接收独立于 Windows 蓝牙查询。

目标电脑收到键盘连接事件后，立刻检查 G95NC 并尝试通过本机视频线切换。部分未选中的端口无法接收 DDC/CI，程序会在接入约 130 毫秒后通过局域网请求原电脑协助。原电脑核对随机挑战的响应，确认屏幕仍在显示自己的端口，才向显示器发送指令。此过程无需 Windows 先报告蓝牙断开。直切快捷键在识别唯一一台兼容显示器后直接发送 VCP 0x60，不等蓝牙或局域网。

设备间使用 IPv4 UDP 49357 和 HMAC-SHA256。没有常驻云服务。关闭跟随后可以手动切换。应用不切换鼠标或其他 USB 设备。

## 排查

- 先从正在显示的电脑手动切换。如果手动也失败，请检查 DDC/CI、线材、扩展坞和分屏模式。若无画面，用显示器实体按键切回已知有信号的端口。
- 若只有联动失败，确认键盘名包含 `Air75 V3`、配对文件相同，并检查访客网络隔离、VPN 及防火墙。Windows 必须允许局域网入站通信，才能接收 Mac 发来的请求。
- HDMI 3 受固件影响。[1009.2 的实测](https://github.com/leinardi/monmux/issues/80#issuecomment-6325587801)和 [1008.2 的兼容性报告](https://github.com/rockowitz/ddcutil/issues/397#issuecomment-6935577133)存在差异。部分固件将 HDMI 3 回读为 0x01。
- Apple 芯片使用非公开 IOAVService 接口，系统升级可能影响兼容性。Intel 路径使用 IOI2C，Windows 使用 DXVA2。

## 构建与测试

在 macOS 上安装 Apple Command Line Tools。Windows 交叉编译使用 Zig 0.13.0。

```sh
bash scripts/test.sh
bash build-mac.sh
ZIG="$(command -v zig)" bash build-windows.sh
build/切换输入源.app/Contents/MacOS/G95NC --status
```

离线测试包含六个联动方向、延迟断连、重复包、输入映射、本机立即响应、快捷键事件与本机 UDP 通信。最后一条命令只读取本机键盘及显示器状态。回环延时不等于按下快捷键到亮屏的时间。Windows 真机和不同固件仍需要实际验证。

发行清单由 `scripts/sign.swift` 离线生成。维护者应在仓库外保管签名私钥。自行分发时须更换两端的验证公钥和仓库地址。
