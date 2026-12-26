# PlainSIP for Windows

供可信局域网 PBX 试用的单账号语音客户端。目标环境为 Windows 10 1903 及以上或 Windows 11，x64，中文界面。可执行文件未签名。程序使用系统默认麦克风与扬声器，需允许桌面应用使用麦克风。

[下载 Windows x64 免安装版](https://github.com/mfreceiver/plainsip-win/releases/latest/download/PlainSIP.exe) · [版本说明、源码和校验文件](https://github.com/mfreceiver/plainsip-win/releases)

## 第一次使用

1. 将 PlainSIP.exe 放在当前用户可写的固定目录并启动。右键点击系统托盘中的 PlainSIP 图标，选择“设置”。通话时该菜单项暂时禁用。
2. 填写 SIP 地址（IPv4 地址或主机名）、UDP 端口（默认 5060）、用户名和密码，点击“保存并注册”。用户名同时用作认证用户名。应用名旁显示注册状态。可在“快速拨号”填写一个分机号、电话号码或功能码，点击“保存快速拨号”，无需重新注册。返回拨号盘时会放弃未保存的输入。
3. 输入分机号或功能码，点击中间的电话图标呼叫。右侧闪电图标直接拨打已保存的快速拨号号码。拨号不自动添加前缀，SIP URI 中的 # 编码为 %23。若交换机需要指定分机抢接，可直接拨完整功能码。
4. 点击呼叫按钮左边的时钟图标进入通话记录。点击右侧电话图标重拨，文件夹图标定位录音，纸张图标打开备注。也可选中条目按 Enter 重拨，Ctrl + Enter 定位录音。点击左上角返回箭头或按 Esc 回到拨号盘。挂机后号码自动清空。
5. 拖动标题区域可移动窗口。下次启动时恢复上次位置，若显示器或分辨率变化，窗口会调整到最近的可用工作区。图钉切换置顶，短横线将窗口收至托盘，左键点击托盘图标恢复，右键可退出。“注销”仅对本次运行生效。登录自启和自动录音在勾选或取消时立即保存。移动程序后请关闭再打开登录自启以更新路径。
6. 通话中用拨号盘发送 DTMF（优先 RTP telephone-event，失败时尝试 SIP INFO）。底部麦克风和扬声器图标旁的电平每 70 毫秒刷新。接通后，点击麦克风图标或输入电平条可静音，对端和录音都听不到本地声音。点击扬声器图标或输出电平条可屏蔽本机播放，仍会录下对方声音（若已开启录音）。两项可独立切换，静音时显示红色斜线，对应电平归零，再次点击恢复。挂机后两项重置，空闲时两条电平均归零。

## 快速拨号快捷键

在托盘菜单打开设置，点击“全局快捷键”输入框，按下组合键（例如 Ctrl + Alt + F8）或单个 F1 至 F11，再点击“保存快速拨号”。快捷键默认留空。使用 Ctrl 或 Alt 组合键时请避开其他应用常用的快捷键。若新快捷键无法注册，原号码和快捷键保持不变。

- 已注册且空闲时，在其他应用中或缩至托盘后按快捷键，会打开拨号盘并立即拨出已保存的号码。设置页显示期间、通话中和未注册时不会触发拨号。
- 点击“清除快捷键”再保存，可只保留闪电按钮。若要同时删除号码，请在保存前清空号码框。
- 升级时沿用旧版抢接码。快速拨号号码和快捷键一起保存，账号的“保存并注册”不会应用尚未保存的快速拨号修改。

## 通话备注与录音

- 通话中点击“备注”输入多行文字，停顿约半秒、切回拨号盘或挂机时自动保存。输入数字和功能码不会发送 DTMF。无需开启录音即可记备注。
- 自动录音默认关闭。在设置里勾选“接通后自动录音”，下一次接通且音频就绪后开始录音。录音时，“通话中”左侧显示闪烁红点，挂机后录音结束。通话操作区只保留等宽的“挂机”和“备注”，通话期间无法手动开始或停止录音。
- 录音和备注位于 PlainSIP.exe 同级的 Recordings 子目录，文件名使用拨出时的本地时间，例如 `20261226-153021-125.txt` 和 `20261226-153021-125.m4a`。备注为 UTF-8 纯文本。挂机后后台将 WAV 转为单声道 AAC-LC（目标 24 kbps）并封装成 M4A，转换失败时保留 WAV。
- 文件未加密，不自动清理。清空通话记录不会删除文件。移动程序时请一起移动 Recordings 目录。旧版录音仍在 `%LOCALAPPDATA%\PlainSIP\Recordings`，旧记录没有保存文件关联。录音前请确认已取得必要同意。

## 运行范围和数据

- 沿用 Android PlainSIP 的外呼和手动抢接模式，直接来电返回 486 Busy Here。同一时间只发起一路呼叫。保持注册直至注销或退出。
- 单个 SIP 地址，IPv4 / UDP，音频使用 RTP。仅用于可信网络，未配置 TLS 或媒体加密。没有视频、消息界面、在线状态、多账号、更新请求、外部通讯录或遥测。未启用 STUN、ICE、TURN、UPnP 和 NAT 地址改写。底层 PJSIP 仍包含通用协议模块。
- 通话记录保存在 PlainSIP.exe 同目录的 `Recents.txt`，最近 200 条外呼按时间倒序排列。文件为 UTF-8 明文，每行一条，通话摘要、号码和录音／备注时间标识用制表符分隔。共享程序目录的用户也能读取这些记录。
- 若不存在 `Recents.txt`，启动时会从当前用户注册表导入旧版 History，成功写入文件后删除旧值。已有文件（即使为空）时以文件为准。移动程序时请一并移动 `Recents.txt` 和 `Recordings`。
- 用户注册表 HKCU\Software\PlainSIP 内，Account 和 SpeedDial 由当前 Windows 用户的 DPAPI 加密。Automatic 保存自动录音偏好，WindowPosition 保存窗口左上角坐标。新版不再读取或写入旧版 Contacts，升级时保留原数据。自启使用 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 下的 PlainSIP 值。
- 卸载时先取消自启，退出后删除程序。需要清除本机数据时另行处理上述注册表项、Recents.txt 和 Recordings 目录。

## 源码与构建

从 MicroSIP 3.23.7 提取并适配 PJSUA 外呼、音频连接、DTMF 和录音逻辑，见 sip.h。以 Win32 对话框替换原 MFC 界面和多账号配置。没有移植 Android 源代码。来源、版本及许可证见 THIRD_PARTY.md 与 LICENSE。

在 Debian 13 x86_64 上安装 build-essential、make、curl、ca-certificates、g++-mingw-w64-x86-64-posix 和 binutils-mingw-w64-x86-64。使用 MinGW-w64 POSIX 工具链。在源码目录执行以下命令。

```sh
bash build.sh
g++ -std=c++17 tests/check.cpp -o build/check && build/check
```

生成 dist/PlainSIP.exe。发布时运行 `bash package.sh`，仅上传 `dist/PlainSIP.exe` 和 `dist/SHA256SUMS`。对应版本的源码可从 GitHub Release 的 Source code 下载。

初次构建会校验并解压 build/pj.tar.gz 和 build/ffmpeg.tar.xz，缺失时从上游下载 PJPROJECT 2.16 和 FFmpeg 7.1.2。构建缓存包含绝对路径，移动后须从干净源码重建。

## 回环测试

测试使用独立的临时 Wine 环境和虚拟声卡。测试程序使用 Software\PlainSIPTest 注册表项，每次测试前清空该测试项。请先退出其他实例。仅在隔离环境执行。

```sh
testdir=$(mktemp -d build/smoke.XXXXXX)
bash build.sh APP=tests/smoke.cpp OUT="$testdir/smoke.exe"
python3 tests/pbx.py &
peer=$!
wine64 "$testdir/smoke.exe" && wait "$peer"
```

模拟端仅监听 127.0.0.1 的 UDP 15070 与 15072，检查 Digest 请求头（不校验密码）、拒接、抢接 URI、无视频和 ICE 候选、接通、DTMF 5 与挂断，向客户端回送测试音频。测试程序还检查托盘快捷键拨号、清除和重载快捷键、设置独立保存、返回时丢弃未保存的修改、账号加密读回、拨号盘和页面切换、窗口位置恢复、输出电平、麦克风和扬声器独立静音、自动录音、通话备注、挂机清空、历史迁移和文件读回。每次测试需使用新的测试目录。重新启动模拟端后可用 /notes 参数测试关闭录音时的备注功能。测试不覆盖真实麦克风、扬声器、现场 PBX 规则和 Windows 登录自启。部署前请用测试分机核对双向通话、静音、抢接、录音回放和重新登录后的托盘状态。
