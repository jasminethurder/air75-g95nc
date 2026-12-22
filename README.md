# Air75 × Odyssey G95NC

用快捷键在三台电脑之间切换三星 Odyssey Neo G9 G95NC 的输入源。也可以从 Mac 菜单栏或 Windows 通知区域手动选择。

[下载 macOS 版](https://github.com/jasminethurder/air75-g95nc/releases/latest/download/G95NC-macOS.zip) · [下载 Windows 版](https://github.com/jasminethurder/air75-g95nc/releases/latest/download/G95NC.exe) · [版本说明](https://github.com/jasminethurder/air75-g95nc/releases/latest)

<img src="docs/menu.png" width="290" alt="Mac 菜单中可以选择三台电脑、开关快捷键和一键更新">

| 电脑 | 显示器接口 | DDC/CI 输入值 | Mac 快捷键 | Windows 快捷键 |
|---|---|---|---|---|
| 1 · Mac | HDMI 2 | 0x12 | Control + Option + 1 | Ctrl + Alt + 1 |
| 2 · Mac | DisplayPort | 0x0F | Control + Option + 2 | Ctrl + Alt + 2 |
| 3 · Windows | HDMI 3 | 0x32 | Control + Option + 3 | Ctrl + Alt + 3 |

程序按上表固定映射。适用于单画面模式的 G95NC。Mac 使用 macOS 13 或更新版本，包含 Apple 芯片及 Intel 构建。Windows 使用 64 位 Windows 10 或 11（x64）。程序没有 Apple 公证或 Windows 发布者证书，首次使用时系统可能提醒检查来源。

## 使用

1. 在三台电脑上各运行一份程序，并保持运行。请放在当前用户可写的文件夹里。
2. 按快捷键切换画面。例如从电脑 1 切到电脑 2，在电脑 1 上按 Control + Option + 2。
3. 再用键盘自己的按键切换蓝牙，例如 Air75 V3 的 Fn + 2。

快捷键只切显示器，不切换键盘和鼠标。数字使用主键区。如果与常用软件、旁白或 AltGr 输入冲突，可以在菜单中关闭。

1.4 移除了跟随键盘蓝牙切换的功能，不再检测蓝牙，也不再使用局域网。旧版留下的 `Air75.key` 已无用处，三台电脑都升级后可以删除。

## 更新

从 1.2.0 起，每台电脑可以在菜单中点击 **一键更新**。程序只在点击时请求 GitHub Releases，先验证发布清单的 P-256 签名，再核对安装包的 SHA-256 摘要。通过检查且版本号更高才会替换当前程序并重新启动。Windows 会保留旧程序的 `.prev` 副本，确认新版正常后可删除。

1.1 没有内置更新入口，需退出旧版并打开新版。

## 工作原理

快捷键通过操作系统注册，不收集其他键入内容。按下后，程序确认只连接了一台兼容的 G95NC，随即通过本机视频线写入 VCP 0x60，中间不读取当前输入，也不等待蓝牙或网络。正在进行的状态读取会让位给切换指令。

从菜单或 Mac 快捷键切换后，约 2.5 秒会核对一次结果。核对不会推迟下一次切换。程序只在点击一键更新时联网。

## 排查

- 先从正在显示的电脑手动切换。如果手动也失败，请检查 DDC/CI、线材、扩展坞和分屏模式。若无画面，用显示器实体按键切回已知有信号的端口。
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

离线测试包含指令格式、显示器识别、输入映射和快捷键事件。最后一条命令只读取显示器状态。Windows 真机和不同固件仍需要实际验证。

发行清单由 `scripts/sign.swift` 离线生成。维护者应在仓库外保管签名私钥。自行分发时须更换两端的验证公钥和仓库地址。
