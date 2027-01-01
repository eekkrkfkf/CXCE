# CXCE 0.2 构建和验证

公开版的 CXCE 目录仅含 WinCE.tns。先按 README.md 用自己的镜像生成 CXCE02 目录，运行时需要其中全部 9 个文件。这里包含 Linux 主机测试代码和目标机器代码。支持指定的中文 DeviceEmulator ARM 镜像、320 × 240 RGB565 和 TI-Nspire CX II。构建时不需要安装电脑版模拟器。

## 在 Windows x64 上重建主机工具（可选）

公开版已提供 vm.exe，使用 Zig 0.14.1 的 C 编译器和 zlib 1.3.1 构建。core/endian.h 增加了 Windows 小端构建条件。计算器程序 WinCE.tns 保留原版字节。若要重建 vm.exe，在 Source 目录打开 PowerShell，确保 zig 可用，执行以下命令。

```powershell
tar -xzf zlib-1.3.1.tar.gz
$z = "zlib-1.3.1"
zig cc -target x86_64-windows-gnu -march=baseline -std=gnu11 -O3 -fwrapv -fno-strict-aliasing -s "-I$z" vm.c core/CPU.c core/MMU.c core/cp15.c core/icache.c core/mem.c "$z/adler32.c" "$z/crc32.c" "$z/compress.c" "$z/deflate.c" "$z/inflate.c" "$z/inffast.c" "$z/inftrees.c" "$z/trees.c" "$z/uncompr.c" "$z/zutil.c" -o vm.exe
```

使用默认路径生成 9 个文件后，在 Source 目录执行 `python test_release.py ../CXCE02 ./vm.exe` 复查。使用 Python 3.12 和标准 zlib 的测试构建可逐字节重现 0.2 的 9 个文件。使用 Python 3.15 和 zlib-ng 的测试构建压缩尺寸不同，桌面状态校验及主机回归测试均通过。不要混用不同批次的数据和存档。

## 从发行包验证

在 Linux 小端主机安装 Python 3、GCC、Make 和 zlib 开发头文件。在 Source 目录执行下列命令。主机回归脚本只写入新建的临时目录。它检查所有内存页、菜单及文件夹画面、断档回退、两个存档都损坏时的保护、时钟变化、供电切换、缺文件和校验错误。

```sh
make vm
python3 test_release.py ../CXCE02
```

计算器端使用 [Ndless SDK](https://github.com/ndless-nspire/Ndless/releases/tag/nightly)，需将其 bin 加入 PATH。本包采用 ndless-sdk_0.615.42304248532.1_amd64.deb 和 ARM GCC 14.2.0。SDK 包 SHA-256 为 d45c628ceccf0bd0a878c019604891caad840d33ab9ac2fb0f5dad5e73948c13。

```sh
make -B WinCE.tns
genzehn --info --input WinCE.tns.zehn
```

保留了本次构建匹配的 WinCE.elf 符号文件。下列测试通过 Python 的 unicorn 和 pyelftools 从 WinCE.tns 加载 Zehn 可执行代码，按重定位表在 ARM926 模型执行 main。仿真替代了 Ndless 调用、文件系统、按键、屏幕和硬件寄存器，无法验证 TI-OS 本身、Ndless 加载器、真机电池图标、寄存器实测值和实际速度。重建时须让脚本读取同一次构建的 ELF 和 TNS。测试输出为当前目录中的 arm-*.raw 和一个测试用 arm-saved.bin。--resume 紧接首次无参数测试运行。

```sh
python3 check_arm.py ../CXCE02
python3 check_arm.py ../CXCE02 --resume
python3 check_arm.py ../CXCE02 --manual
python3 check_arm.py ../CXCE02 --touch
python3 check_arm.py ../CXCE02 --clock
python3 check_arm.py ../CXCE02 --power
python3 check_arm.py ../CXCE02 --explore
python3 check_arm.py ../CXCE02 --missing
python3 check_arm.py ../CXCE02 --short
python3 check_arm.py ../CXCE02 --low-memory
python3 check_arm.py ../CXCE02 --write-fail
```

## 从已有的 0.1 版重建启动文件（可选）

在 Source 里把原版 ZIP 解到独立工作目录，只读取旧包中的 State 和 Data 文件。advance 从原快照的第 65000 虚拟毫秒前进到第 83700 毫秒并导出 desktop.raw，供电和时间的下次驱动访问接近新程序的入口。构建阶段才使用固定初始寄存器值。运行时的读取来自 board.h。原 ZIP 的 SHA-256 为 61f98efd81d3b351b4a45b4111c962b3f3609ddac3650987155cf1615bbd907f。

```sh
make vm WinCE.tns
mkdir -p work
unzip /path/to/CXCE-0.1.zip 'CXCE/*' -d work
(cd work/CXCE && ../../vm advance)
python3 fastpack.py work/CXCE/desktop.raw work/New hot.txt
cp WinCE.tns work/New/
python3 test_release.py work/New
```

desktop.raw 的 SHA-256 为 6a12c9f0e41c6059e784320a9599d7608d7b244d3bb886f73e7eaee301491e7b。用原版 0.1 重建的新 State 和全部 Data 文件已和发行包逐字节比对。

## 从原始镜像冷启动

也可把原始 CE60_ARM_CHS.bin 放在 Source 下，在新目录重现冷启动。前 65000 虚拟毫秒解释了 541982219 条指令，客体对浮点单元的可选探测触发一次未定义指令，之后正常进入系统。这里的初始快照 SHA-256 为 bba90d273661eb3094b2e717f1cc667383e7b8a48240af8290ce70db4c139faf。

```sh
make vm WinCE.tns
mkdir -p cold
python3 pack.py raw CE60_ARM_CHS.bin cold/image.ram
(cd cold && ../vm boot image.ram > boot.log)
python3 pack.py resume cold/snapshot.raw cold/base
(cd cold/base && ../../vm advance)
python3 fastpack.py cold/base/desktop.raw cold/New hot.txt
cp WinCE.tns cold/New/
python3 test_release.py cold/New
```

原 BIN 的 SHA-256 为 f45818280324ca10a58e22dff1e6098dcd9cea4d20d639ac3e75235c8c3be263。B000FF 有 199 条数据记录，入口 0x80075b60 映射至物理地址 0x30075b60。0x81070000 和 0x81624000 两条记录的 32 位字节和比记录值各少 0x2fb，原字节保留。请勿使用不可信的快照和存档。

## 运行原理和边界

- 使用 64 MiB 虚拟 SDRAM，物理基址 0x30000000，显存在 0x33f00000。分块为 8 KiB。hot.txt 是 1122 个常用页的顺序，来自菜单、文件管理器和供电场景的访问记录。热页用字匹配编码或原始字节和 Adler-32，其他页用 zlib。缓存上限为 8 MiB 干净页、1.5 MiB 压缩预读和 24 MiB 写入页，按需分配。实际可用量受 TI-OS 影响。正常运行最多同时打开三个只读数据文件。
- ARM 解释器为部分常用指令和地址转换设置了快速路径。手动构建对照版可用 `gcc -O3 -fwrapv -fno-strict-aliasing -flto -DNO_QUICK vm.c core/*.c -lz -o reference`，再运行 `python3 test_release.py ../CXCE02 ./reference`。本次普通版、对照版和地址及未定义行为检查版的主机测试日志一致。针对这个镜像的空闲循环判断、驱动识别和地址不能直接用于其他版本。
- 磁盘上原始镜像只读。存档写入 CPU/CP15 状态、模拟外设、独立写入页、显存、指针和调度计数。先写另一槽，再关闭并读回校验 CRC32。启动时选取与本版镜像标识一致的最新有效槽。两槽均坏时保留原文件并报错。强制中断、物理存储故障、低内存等情形下最近改动仍可能丢失。保存的会话可能包含用户数据。
- RTC 只读地址 0x90090000，参照 [Ndless 的 gettimeofday](https://github.com/ndless-nspire/Ndless/blob/master/ndless-sdk/libsyscalls/stdlib.cpp)。识别 2020 到 2099 年的 Unix 秒数，默认 UTC+8。无法识别时提示按 T，用硬件计数与手动日期建立时间基准。支持手动输入 2000 至 2099 年。通过模拟 S3C2410 的 0x57000070 到 0x57000088 提供 BCD 日历。时区和计时器重置会影响结果。CE 的软件超时、鼠标双击和任务栏刷新仍使用虚拟毫秒。
- 电源读 CX II 顶部 FOTG210 的 OTGCSR，地址 0xb0000080。判断 B 设备、有效会话或 VBUS、会话结束标志。参考 [Linux FOTG210 驱动](https://github.com/torvalds/linux/blob/master/drivers/usb/fotg210/fotg210-core.c) 和 [Firebird CX II USB 模型](https://github.com/nspire-emus/firebird/blob/master/core/usb_cx2.cpp)。模拟器没有控制 USB 供电或给 ADC 写寄存器。设备在主机模式、休眠、底座供电或特殊充电器上可能无法准确判断。
- 电量估计只识别进入程序前 TI-OS 右上角的电池轮廓和彩色填充。状态栏可能被遮挡、布局不同或已清屏。识别失败或过期时向此镜像的 battdrvr.dll 返回未知标志与百分比，抑制原驱动合成的电压。这里对指定镜像的几个存储指令做了专门处理，未更改 ROM。未实现实时电量或充电电流采样。
- Checks 目录保留测试日志，未附带系统桌面截图。ARM-test.txt 的电源记录依次为交流供电字节、标记和剩余电量的十六进制值。peak 表示测试中受监视的最大堆分配字节数。
- Timing.txt 是 Linux 主机的对照实验。基准、优化解释器和最终布局均用同一个 83700 毫秒快照、同一个 CE 工作量和 VM_LEVEL=25。前两者用 `pack.py resume desktop.raw zlib` 生成的传统布局，最终布局使用 fastpack。每种运行 5 次，交替顺序，统计包含进程启动和输出的耗时中位数，单位为秒。io 只计镜像分块读取调用，不能换算成实机耗时、总字节或物理闪存访问次数。屏幕结果用 SHA-256 核对。所有时间均为主机结果。

## 源码与许可

模拟器采用 GPL-3.0-only，见 core/LICENSE。core 基于 [uARM-Palm/uARM](https://github.com/uARM-Palm/uARM/tree/5b881c095eecd2cd96bf3a8f72b714030349e829) 的 ARM CPU、MMU、CP15、指令缓存和内存总线，保留原版权声明。改动包括状态导入导出、缓存和指令优化、关闭调试桩、内存管理与错误退出。Ndless SDK 和运行库来自 [Ndless](https://github.com/ndless-nspire/Ndless)，相关许可见 Mozilla-Public-License-v1.1.html。计算器版 zlib 许可见 zlib-notice.txt。Windows 工具所用 zlib 源码及许可见 zlib-1.3.1.tar.gz 和 zlib-1.3.1-LICENSE.txt。系统镜像、运行数据和桌面画面归原权利人所有。
