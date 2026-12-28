# 构建与测试

## 源码与构建

从 MicroSIP 3.23.7 提取并适配 PJSUA 外呼、音频连接、DTMF 和录音逻辑，见 [sip.h](../sip.h)。以 Win32 对话框替换原 MFC 界面和多账号配置。没有移植 Android 源代码。来源、版本及许可证见 [THIRD_PARTY.md](../THIRD_PARTY.md) 与 [LICENSE](../LICENSE)。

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

模拟端仅监听 127.0.0.1 的 UDP 15070、15071 和 15072，检查 Digest 请求头（不校验密码）、来电振铃、拒接、对方取消、接听、第二路忙线、远端挂机、抢接 URI、无视频和 ICE 候选、接通、DTMF 5 与挂断，向客户端回送测试音频。测试程序还检查托盘快捷键拨号、清除和重载快捷键、设置独立保存、返回时丢弃未保存的修改、账号加密读回、拨号盘和页面切换、窗口位置恢复、工具窗口样式、最小化按钮、系统最小化和最小化状态均收至托盘、手动更新结果的显示与关闭后丢弃、更新面板随文字收起、“×”按钮与 Esc 关闭面板、关于面板的版本与链接、通话期间不检查更新、输出电平、麦克风和扬声器独立静音、自动录音、通话备注、挂机清空、历史迁移和文件读回。每次测试需使用新的测试目录。重新启动模拟端后可用 /notes 参数测试关闭录音时的备注功能。测试不覆盖真实麦克风、扬声器、现场 PBX 规则和 Windows 登录自启。部署前请用测试分机核对双向通话、静音、抢接、录音回放和重新登录后的托盘状态。
