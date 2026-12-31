# Dmg Converter

**Runs on Windows, Mac and Linux.** Ready-made downloads for each are on the [Releases page](https://github.com/NeHeGL/Dmg-Converter/releases/latest). The Mac version hasn't been tried on a real Mac: if you have one, please test it and open an issue.

## Setup (from the source code)

You only need this if you'd rather build it yourself: download the source code (**Code**, then **Download ZIP**, or `git clone`).

Run `setup.bat` (Windows) or `sh setup.sh` (Linux, macOS). It prepares everything the first time, **builds the .exe** and can start it.
macOS is untested.

## Typical use case: installing macOS in a VM

The most common reason to use this tool is converting a macOS installer/recovery `.dmg` (for example, a `BaseSystem.dmg` for a given macOS version) into a raw `.img` file that a virtual machine can boot from directly. In QEMU, that looks like attaching the converted file as a plain hard disk:

```
-drive id=InstallMedia,if=none,format=raw,file=output.img
-device ide-hd,bus=sata.3,drive=InstallMedia
```

This works because the conversion preserves the original disk's GPT partition layout exactly — the VM's bootloader (e.g. OpenCore) reads it the same way it would read a real disk.

---

## What's New

### v2.0.0

- **Fixed: most DMGs could not be converted correctly.** zlib blocks (the usual kind) failed, and ADC, bzip2, LZFSE and LZMA blocks gave a wrong image while reporting success. All are now decoded, and a DMG that cannot be decoded exactly stops with an error and leaves no image. Redo any image made with v1.x.
- **Added:** LZMA support (Firefox uses it).
- **Added:** Linux and macOS builds, with the same drag-and-drop window and command line.
- **Fixed:** a failed conversion no longer leaves a partial `.img` behind.

### Earlier

- **Fixed a critical bug** in the block-copy logic: partition data was being written at the wrong offset in the output file (missing each partition's base sector position), corrupting the GPT layout of every converted image. All conversions before this fix are unusable and should be redone.
- **Removed the VirtualBox VMDK wrapper** (`-vm` flag / GUI auto-wrap). The tool now does one thing — DMG → raw `.img` — rather than also managing a second virtualization platform's disk format.
- **Output is now always `.img`**, never `.iso`. A DMG's disk layout is raw GPT, not a CD-ROM filesystem, so labeling it `.iso` was always misleading — see [Why `.img`, not `.iso`](#why-img-not-iso) below.

---

## Overview

**DMG-Converter is a dual-mode application** — the same single `.exe` works both as a GUI desktop app and as a command-line tool, depending on how you launch it.

| Launch method                      | Mode                                           |
|------------------------------------|------------------------------------------------|
| Double-click `DMG-Converter.exe`   | **GUI** — dark-themed drag & drop window       |
| Run from a terminal with arguments | **CLI** — output goes to your existing console |

No installer required. No Visual C++ Redistributable required. Just download and run.

---

## GUI Mode

Double-click `DMG-Converter.exe` (or run it with no arguments). A dark-themed window opens:

- **Drag & drop** a `.dmg` file onto the window, or **click anywhere** to browse
- Conversion starts automatically — a progress bar tracks the operation
- A dialog confirms completion and shows the output filename
- Output is saved next to the input file as `.img`

<p align="center"><img src="app_image.jpg" width="400" alt="DMG-Converter GUI"></p>

---

## CLI Mode

Run from cmd or PowerShell with arguments:

```
DMG-Converter.exe input.dmg                  Convert to .img
DMG-Converter.exe input.dmg output.img       Convert to a specific output path
DMG-Converter.exe -l input.dmg               List all partitions inside the DMG
DMG-Converter.exe -h                         Show help
```

### Examples

```bat
DMG-Converter.exe installer.dmg
DMG-Converter.exe installer.dmg C:\Images\output.img
DMG-Converter.exe -l installer.dmg
```

---

## Why `.img`, not `.iso`

Modern macOS installer/recovery DMGs are **raw GPT-partitioned disk images** (APFS or HFS+), not CD-ROM filesystems. There's no meaningful way to turn one into a real ISO9660 image — the on-disk structures are fundamentally different formats. Earlier versions of this tool sometimes named the output `.iso`, which was misleading: the bytes were always a raw disk dump, never actual ISO9660. The output is now always `.img`, which is also exactly what tools like QEMU expect when attaching it as a virtual hard disk (`-drive file=output.img,format=raw`).

---

## Supported DMG features

- Block types: **zlib**, **bzip2**, **LZMA**, **LZFSE**, **ADC**, **raw** and zero-fill. Firefox's LZMA images are covered. A DMG with any other compression stops with an error.
- Preserves the DMG's original GPT partition layout byte-for-byte, so the output boots the same way the source disk would

---

## Dependencies

The program needs nothing installed. The first build downloads [miniz](https://github.com/richgel999/miniz), [bzip2](https://sourceware.org/bzip2/), [XZ Utils](https://tukaani.org/xz/) and [lzfse](https://github.com/lzfse/lzfse) and builds them in; Linux and macOS also get [FLTK](https://www.fltk.org/) for the window. On Windows the MSVC runtime is statically linked.

---

## Author

2026 Jeff Molofee (NeHe)

## License

Licensed under the **GNU General Public License v3.0** (GPL-3.0). Free to use and change; if you share a modified version, you must share its source under the same license. See [LICENSE](LICENSE).

© 2026 Jeff Molofee

## Support

If you find this project useful, you can support my work on [Ko-fi](https://ko-fi.com/nehegl).

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/nehegl)
