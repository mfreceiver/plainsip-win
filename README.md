# PlainSIP for Windows 0.1.0

供可信局域网 PBX 试用的单账号语音客户端。目标环境为 Windows 10 1903 及以上或 Windows 11，x64，中文界面。可执行文件未签名。程序使用系统默认麦克风与扬声器，需允许桌面应用使用麦克风。

[下载 Windows x64 免安装版](https://github.com/mfreceiver/plainsip-win/releases/latest/download/PlainSIP-win-x64.zip) · [版本说明、完整源码和校验文件](https://github.com/mfreceiver/plainsip-win/releases)

## 第一次使用

1. 将 PlainSIP.exe 放在固定目录并启动。启动后默认显示拨号盘，左上角显示注册状态。在右上角“设置”填 PBX 的 IPv4 地址或主机名、UDP 端口（默认 5060）、分机用户名和密码。用户名同时用作认证用户名。
2. 按本机交换机配置填写完整抢接码。留空仍可普通外呼。单击“保存并注册”，右上角应显示“已注册”。注册失败时可重新保存，检查端口、账号和密码。
3. 在“拨号”输入分机或功能码并呼叫。“抢接”直接呼叫已保存的抢接码。拨号不自动添加前缀，SIP URI 中的 # 编码为 %23。若交换机需要指定分机抢接，可直接拨完整功能码。
4. 点击右上角“通话记录”，双击记录或选中后点“重拨”。“返回拨号”或 Esc 可回到拨号盘。拨号页按 Enter 呼叫。
5. 通话中用拨号盘发送 DTMF（优先 RTP telephone-event，失败时尝试 SIP INFO）。静音时断开本地麦克风至对端和录音器的音频连接。手动开启录音，停止或挂机后在“通话记录”里的“录音目录”查看 WAV。底部输入、输出电平分别读取麦克风和扬声器方向的通话音频，每 70 毫秒刷新。静音时输入归零，空闲时两条均归零。
6. 关闭窗口会驻留托盘，左键恢复，右键可退出。“注销”仅对本次运行生效。勾选登录自启后需保存，移动程序后应再次保存。

## 运行范围和数据

- 沿用 Android PlainSIP 的外呼和手动抢接模式，直接来电返回 486 Busy Here。同一时间只发起一路呼叫。保持注册直至注销或退出。
- 单个 PBX 地址，IPv4 / UDP，音频使用 RTP。仅用于可信网络，未配置 TLS 或媒体加密。没有视频、消息界面、在线状态、多账号、更新请求、外部通讯录或遥测。未启用 STUN、ICE、TURN、UPnP 和 NAT 地址改写。底层 PJSIP 仍包含通用协议模块。
- 用户注册表 HKCU\Software\PlainSIP 内，Account 由当前 Windows 用户的 DPAPI 加密。History（最近 200 条外呼）未加密。新版不再读取或写入旧版 Contacts，升级时保留原数据。自启使用 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 下的 PlainSIP 值。
- 录音默认关闭。文件保存在 %LOCALAPPDATA%\PlainSIP\Recordings，未加密且不自动删除。清空历史不会删除录音。录音前请确认已取得必要同意。
- 卸载时先取消自启并保存，退出后删除程序。需要清除本机数据时另行处理上述注册表项与录音文件。

## 源码与构建

从 MicroSIP 3.23.7 提取并适配 PJSUA 外呼、音频连接、DTMF 和录音逻辑，见 sip.h。以 Win32 对话框替换原 MFC 界面和多账号配置。没有移植 Android 源代码。来源、版本及许可证见 THIRD_PARTY.md 与 LICENSE。

在 Debian 13 x86_64 上安装 build-essential、make、curl、ca-certificates、g++-mingw-w64-x86-64-posix 和 binutils-mingw-w64-x86-64。使用 MinGW-w64 POSIX 工具链。在源码目录执行以下命令。

```sh
bash build.sh
g++ -std=c++17 tests/check.cpp -o build/check && build/check
```

生成 dist/PlainSIP.exe。初次构建会校验并解压 build/pj.tar.gz，若缺失会从 PJSIP 上游下载 2.16 源码。构建缓存包含绝对路径，移动后须从干净源码重建。

## 回环测试

测试使用独立的临时 Wine 环境和虚拟声卡。测试程序使用 Software\PlainSIPTest 注册表项，每次测试前清空该测试项。请先退出其他实例。仅在隔离环境执行。

```sh
bash build.sh APP=tests/smoke.cpp OUT=build/smoke.exe
python3 tests/pbx.py &
peer=$!
wine64 build/smoke.exe && wait "$peer"
```

模拟端仅监听 127.0.0.1 的 UDP 15070 与 15072，检查 Digest 请求头（不校验密码）、拒接、抢接 URI、无视频和 ICE 候选、接通、DTMF 5 与挂断，向客户端回送测试音频。测试程序还检查账号加密读回、拨号盘和页面切换、输出电平、静音切换、录音和历史。测试不覆盖真实麦克风、扬声器、现场 PBX 规则和 Windows 登录自启。部署前请用测试分机核对双向通话、静音、抢接、录音回放和重新登录后的托盘状态。
