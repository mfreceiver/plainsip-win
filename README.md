# PlainSIP for Windows

供可信局域网 PBX 使用的免安装单账号 SIP 电话，支持 Windows 10 1903 及以上和 Windows 11 x64，中文界面。使用系统默认麦克风与扬声器，需允许桌面应用使用麦克风。程序未签名。

[下载 PlainSIP.exe](https://github.com/mfreceiver/plainsip-win/releases/latest/download/PlainSIP.exe) · [版本说明及 SHA256SUMS 校验文件](https://github.com/mfreceiver/plainsip-win/releases)

## 第一次使用

1. 将 PlainSIP.exe 放在当前用户可写的固定目录并启动。程序不显示任务栏按钮，窗口显示、收至托盘或登录自启时，任务栏上都只有托盘图标。右键点击系统托盘中的 PlainSIP 图标，选择“设置”。通话时该菜单项暂时禁用。
2. 填写 SIP 地址（IPv4 地址或主机名）、UDP 端口（默认 5060）、用户名和密码，点击“保存并注册”。用户名同时用作认证用户名。应用名旁显示注册状态。可在“快速拨号”填写一个分机号、电话号码或功能码，点击“保存快速拨号”，无需重新注册。返回拨号盘时会放弃未保存的输入。
3. 输入分机号或功能码，点击中间的电话图标呼叫。右侧闪电图标直接拨打已保存的快速拨号号码。拨号不自动添加前缀，SIP URI 中的 # 编码为 %23。若交换机需要指定分机抢接，可直接拨完整功能码。

## 检查更新

右键点击托盘图标，选择“检查更新”。程序只在此时访问 GitHub 查询最新正式版，启动后和运行期间不会自动检查。检查时不会发送账号、号码、通话记录或录音。

发现新版后点击“下载更新”。客户端通过 HTTPS 从同一版本下载程序和 SHA256SUMS，校验通过后点击“安装并重启”。请先保存设置。振铃、拨号和通话期间不能检查或安装。升级保留账号、通话记录、录音和备注，旧程序在同目录保留为 `PlainSIP.exe.v版本号.bak`，确认新版可用后可删除。

程序没有数字签名，校验文件与程序来自同一 GitHub 发布页。请使用当前用户独享且可写的目录。若下载或替换失败，可退出后从上方链接手动升级。

右键菜单的“关于 PlainSIP”显示应用名、版本、项目网址、许可证和第三方组件声明，点击网址或声明可在浏览器中打开。

## 运行范围和数据

- 支持直接接听、外呼和手动抢接。同一时间仅处理一路通话，振铃、拨号或通话时对第二路来电回复 486 Busy Here。保持注册直至注销或退出。
- 单个 SIP 地址，IPv4 / UDP，音频使用 RTP。仅用于可信网络，未配置 TLS 或媒体加密。没有视频、消息界面、在线状态、多账号、外部通讯录或遥测。未启用 STUN、ICE、TURN、UPnP 和 NAT 地址改写。底层 PJSIP 仍包含通用协议模块。
- 通话记录保存在 PlainSIP.exe 同目录的 `Recents.txt`，最近 200 条通话记录按时间倒序排列。文件为 UTF-8 明文，每行一条，通话摘要、号码和录音／备注时间标识用制表符分隔。共享程序目录的用户也能读取这些记录。
- 若不存在 `Recents.txt`，启动时会从当前用户注册表导入旧版 History，成功写入文件后删除旧值。已有文件（即使为空）时以文件为准。移动程序时请一并移动 `Recents.txt` 和 `Recordings`。
- 用户注册表 HKCU\Software\PlainSIP 内，Account 和 SpeedDial 由当前 Windows 用户的 DPAPI 加密。Automatic 保存自动录音偏好，WindowPosition 保存窗口左上角坐标。新版不再读取或写入旧版 Contacts 和 AutoUpdate，升级时保留原数据。自启使用 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 下的 PlainSIP 值。
- 卸载时先取消自启，退出后删除程序。需要清除本机数据时另行处理上述注册表项、Recents.txt 和 Recordings 目录。

## 更多

[使用手册](docs/USAGE.md) · [构建与测试](docs/DEVELOPMENT.md) · [发布说明维护](docs/RELEASING.md) · [第三方声明](THIRD_PARTY.md) · [许可证](LICENSE)
