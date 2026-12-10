# 2fa_extended (2FA 扩展)

A dependency-free command line TOTP (time-based one-time password) client written in
C++. It is compatible with Google Authenticator, 1Password, Aegis and similar apps
(SHA-1, 30 second period, 6 digits) and keeps the keys in a small plain-text file.

一个无第三方依赖的 C++ 命令行 TOTP（基于时间的动态口令）客户端，兼容 Google
Authenticator、1Password、Aegis 等应用（SHA-1 / 30 秒周期 / 6 位数字），密钥保存在
一个纯文本文件中。

## Features (功能)

- `-all` / 列出所有名字及当前动态码
- `-l` / 只列出所有名字
- `-n <name>` / 输出某个名字对应的 6 位动态码（不足 6 位会补前导零）
- `-a <name>` / 追加一条密钥（Base32，大小写和结尾的 `=` 都可以）
- `-c` / 把动态码复制到系统剪贴板（macOS `pbcopy`、Windows 剪贴板、
  Linux `wl-copy` / `xclip` / `xsel`）
- 30 秒倒计时进度条：默认只在终端中显示，`-p` 强制显示，`-q` 关闭
- `-v` / 显示版本号，`-h` / 显示帮助
- 在终端中输入密钥时关闭回显；保存密钥后自动把密钥文件权限收紧为 `0600`（POSIX）

## Build (构建)

需要 CMake >= 3.10 和 C++17 编译器：

```shell
mkdir -p build && cd build
cmake ..
make
./2fa -h
```

也可以直接编译（本机没有 cmake 时）：

```shell
c++ -std=c++17 -O2 main.cpp src/ProgressBar.cpp -o 2fa
```

版本号在编译时注入：`CMakeLists.txt` 的 `project(2fa VERSION 1.0.1 ...)` 会通过
`-DTFA_VERSION="1.0.1"` 编译宏传给代码；手动 `c++` 编译时使用
[include/version.h](include/version.h) 里的默认值 `1.0.0`。发版时改
`CMakeLists.txt` 里的 `VERSION` 即可，用 `./2fa -v` 查看。

## Usage (使用方法)

```text
2fa 1.0.1

Usage: 2fa [option]...

  -all            print every saved name with its current code
  -a <name> [-c]  add a key (the Base32 secret is read from stdin)
  -l              list saved names
  -n <name> [-c]  print the code for <name>
  -c              also copy the code to the system clipboard
  -p              force the 30-second countdown (default: only on a terminal)
  -q              never show the countdown
  -h, --help      show this help
  -v, --version   show the version

Without arguments 2fa asks for a key and prints its code.
```

示例：

```shell
./2fa -a GitHub          # 提示输入密钥，保存为 GitHub 并输出动态码
./2fa -l                 # GitHub
./2fa -n GitHub          # your dynamic token:123456
./2fa -n GitHub -c       # 输出并复制到剪贴板
./2fa -all               # Name: GitHub, Token: 123456
./2fa -v                 # 2fa 1.0.1
./2fa                    # 交互式：输入密钥 -> 是否保存 -> 输出动态码
```

不带参数时，2fa 从标准输入读取 Base32 密钥并打印动态码，然后询问是否保存以及保存
用的名字。

动态码由密钥和当前时间共同决定，因此系统时钟的误差需要小于 30 秒（开启 NTP 即可）。

## Key file (密钥文件)

默认路径：

- macOS: `/private/etc/2fa/2fakey.key`
- Linux: `~/.config/2fa/2fakey.key`
- Windows: `%USERPROFILE%\2fakey.key`

可以用环境变量覆盖，便于测试或多套密钥：

```shell
TWOFA_KEY_FILE=/path/to/2fakey.key ./2fa -l
```

文件格式是每两条一组，一条 `name:`、一条 `secret:`：

```text
name:GitHub
secret:JBSWY3DPEHPK3PXP
```

在 POSIX 系统上，每次保存后会把文件权限设为 `0600`。

## Security notes (安全提示)

- 密钥文件是**明文**的，能读到文件的人就能生成你的动态码；不要提交到公开仓库，
  也不要同步到共享目录（`.gitignore` 已忽略 `*.key`）。
- `-all` 会一次性打印所有动态码，在共享屏幕上使用前请留意。
- 本项目不处理 `otpauth://` 链接和二维码，需要手工填入 Base32 密钥。

## License (许可)

Apache License 2.0, see [LICENSE](LICENSE).
