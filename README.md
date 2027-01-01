# CXCE 0.2 · Windows CE on the TI-Nspire CX II

[**Download CXCE 0.2 (ZIP)**](https://github.com/eekkrkfkf/CXCE/releases/download/v0.2/CXCE-0.2.zip) · [Release notes](https://github.com/eekkrkfkf/CXCE/releases/tag/v0.2) · [中文说明](#中文说明)

CXCE emulates an ARM board for the Simplified Chinese Windows CE 6.0 DeviceEmulator image. It targets the **TI-Nspire CX II** with Ndless and TI-OS 6.2.0.333. The display is 320 × 240. **Experimental.** Host and simulated ARM tests are available. Operation on a physical calculator remains unverified.

The ZIP contains the Ndless program, emulator source, a Windows x64 preparation tool, test logs and build instructions. **Supply your own matching OS image.** Windows CE, memory snapshots and user saves are excluded.

## Prepare the calculator files

Use a copy of `CE60_ARM_CHS.bin` you are entitled to use. CXCE checks the SHA-256 below because its board model and driver support depend on this exact build.

```text
f45818280324ca10a58e22dff1e6098dcd9cea4d20d639ac3e75235c8c3be263
```

1. Extract the release ZIP on your computer. Open a terminal in the folder containing `prepare.py`. Reserve about 400 MiB of free space for temporary files.
2. Run the command for your platform, substituting your image path. The tool boots the image locally, checks the desktop state and verifies all memory pages.
3. When you see **Verified**, transfer all nine files from the new **CXCE02** folder to a single new folder on the calculator. Allow about 25 MiB for the files and at least 5 MiB extra for saves. Back up existing documents and keep each version separate.
4. With Ndless installed, open **WinCE** in My Documents. The first screen may show a placeholder time and power icon until the guest refreshes them.

**Windows x64** with Python 3 installed

```powershell
python prepare.py "C:\Images\CE60_ARM_CHS.bin"
```

**Linux** on a little-endian host with Python 3, GCC, Make and zlib development headers

```sh
make -C Source vm
python3 prepare.py /path/to/CE60_ARM_CHS.bin
```

The expected image has two known record checksum discrepancies. An instruction warning during the guest's floating-point probe is also expected. Wait for the final verification message. The script refuses to overwrite an existing folder. Use `-o NEW_FOLDER` for another build.

The nine files are `WinCE.tns`, `State.tns` and `Data0.tns` through `Data6.tns`. Keep them together. Compression can vary between Python builds, so retain your original file set with its saves.

## Controls

| Action | Keys |
| --- | --- |
| Move pointer | Touchpad or 4 / 6 / 8 / 2. Hold Shift for fine movement. |
| Click / drag | Enter, touchpad press or 5. Hold 5 to drag. |
| Double-click / Start | 9 / 0 |
| Check clock and power / set local time | 1 or I / T |
| Save / save and exit | S / Esc |
| Exit and discard unsaved changes | Ctrl + Esc |

Keep both `ResumeA.tns` and `ResumeB.tns` when backing up. They alternate on each save. Do not power off during a save. The battery estimate is approximate. Audio, networking, GPS, external storage and a full keyboard are unavailable.

## 中文说明

[下载 CXCE 0.2](https://github.com/eekkrkfkf/CXCE/releases/download/v0.2/CXCE-0.2.zip)。此实验版面向安装了 Ndless 的 TI-Nspire CX II，目标系统为 TI-OS 6.2.0.333，尚未在实体计算器上验证。公开包包含模拟器、源码、Windows x64 生成工具及测试记录。请自备有权使用、符合上方 SHA-256 的简体中文 Windows CE 6.0 镜像。

1. 在电脑上解压发行包，在 `prepare.py` 所在目录打开终端。Windows 用户安装 Python 3 后执行上方 Windows 命令，换成自己的镜像路径。Linux 用户先编译主机工具。
2. 两条 BIN 记录校验提示和一次浮点探测指令提示属于已知现象。等到出现 **Verified**，将新生成的 `CXCE02` 中的 9 个文件一起传到计算器的新文件夹，预留至少 5 MiB 存档空间。
3. 在“我的文档”中打开 **WinCE**。按 1 查看时钟和电源，按 T 校时，按 S 存档，按 Esc 保存退出。完整按键、恢复方法和故障排查见发行包中的 `README.zh-CN.txt`。

## Source and licenses

The release includes `Source/BUILD.md` with build and verification instructions. CXCE is licensed under **GPL-3.0-only**. The ARM core derives from [uARM](https://github.com/uARM-Palm/uARM/tree/5b881c095eecd2cd96bf3a8f72b714030349e829). The package includes the applicable Ndless and zlib notices. No Windows CE license or system data is supplied.

