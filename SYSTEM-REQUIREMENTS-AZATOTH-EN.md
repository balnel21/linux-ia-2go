# System Requirements — Azatoth 0.1.5 mini

This document specifies the **minimum** and **recommended** hardware requirements for **Azatoth 0.1.5 mini** (Void Linux + IceWM + `llama.cpp` + `LFM3 1.7B Frontend Coder heretic Q4_K_M`), based on actual measurements.

---

## Summary Table

| Component | Minimum (works, slower AI) | Recommended (comfortable) |
|---|---|---|
| **CPU** | 64-bit x86_64, 2 cores with **SSE4.2** (generic `x64` fallback included, very slow) | 64-bit x86_64, **4+ cores** with **AVX2** (Intel Core 4th gen+ or AMD Ryzen) |
| **RAM** | **2 GB** (zram enabled automatically at 75% of RAM) | **4 GB to 8 GB** (zero swap pressure, ample headroom) |
| **USB stick (live mode)** | **4 GB** (1.7 GB ISO + small `AZATOTH_DATA` persistence partition) | **8 GB to 16 GB** USB 3.0 (faster model reads + room for projects, discussions & KV cache) |
| **Disk (installed)** | **8 GB** minimum enforced by the installer (~6.0 GB used: ~2.45 GB rootfs + 1.05 GB model + 2.5 GB `/swapfile`) | **20 GB** SSD (headroom for apps, documents, discussions & updates) |
| **Firmware** | Legacy BIOS (CSM) or 64-bit UEFI (**Secure Boot supported** via one-time MOK key enrollment) | 64-bit UEFI (**Secure Boot enabled** or disabled) or Legacy BIOS |
| **GPU** | None required: Xorg/Mesa software rendering works fine (1024×768 min.) | Integrated Intel/AMD GPU or software rendering (1280×800 or 1920×1080) |
| **Expected AI speed** | **~5–6 tok/s** on SSE4.2 (2 cores) → ~800-token app in **~2m 30s** *(~1.7 tok/s / ~8 min on x64 without SSE4.2)* | **~15–25 tok/s** on AVX2 (4 cores) → ~800-token app in **~35–55 s** |

---

## Measured Numbers & Method

### 1. AI engine speed (`llama-server`, LFM3 1.7B Q4_K_M, `-c 4096 --no-repack`)

Measured on the build host (**Intel Xeon server CPU**, 8 vCPU, Linux x86_64) by testing the shipped dynamic CPU backends (`AVX2`, `libggml-cpu-sse42.so` only, and `libggml-cpu-x64.so` only):

| CPU Backend | Threads | Prompt eval (pp) | Generation (tg) | Est. time for ~800-token app | `llama-server` Peak RSS |
|---|---:|---:|---:|---:|---:|
| **AVX2 (native)** | 1 | 37.2 tok/s | 5.5 tok/s | ~2m 26s (146 s) | 1,228 MiB |
| **AVX2 (native)** | 2 | 73.7 tok/s | 10.5 tok/s | ~1m 16s (76 s) | 1,228 MiB |
| **AVX2 (native)** | 4 | 127.3 tok/s | 20.3 tok/s | **~39 s** | 1,229 MiB |
| **SSE4.2 only** *(older CPU, no AVX2)* | 2 | 7.7 tok/s | 5.5 tok/s | ~2m 26s (146 s) | 1,227 MiB |
| **SSE4.2 only** *(older CPU, no AVX2)* | 4 | 15.3 tok/s | 10.7 tok/s | ~1m 15s (75 s) | 1,227 MiB |
| **x64 generic** *(no SSE4.2)* | 2 | 2.1 tok/s | 1.7 tok/s | ~7m 49s (469 s) | — |
| **x64 generic** *(no SSE4.2)* | 4 | 4.1 tok/s | 3.4 tok/s | ~3m 57s (237 s) | — |

> **Real-world PC estimates** *(build host is a server Intel Xeon)*:
> - **AMD Ryzen laptop/desktop (4+ cores AVX2, 8 GB RAM)** *(estimate)*: typically similar to or slightly faster than AVX2-4T (~18–25 tok/s, **~32–45 s** for an 800-token app), depending on DDR4/DDR5 memory bandwidth.
> - **Older dual-core 2 GB RAM PC (e.g. Core 2 Duo / Pentium / Celeron / 1st–3rd gen Core i3)** *(estimate)*: ~3–6 tok/s on SSE4.2 (**~2–4 min** for 800 tokens), or ~1–2 tok/s without SSE4.2 (**~7–10 min**).

### 2. RAM measured in QEMU (2 GB VM)

Tested inside a **2,048 MiB RAM** QEMU VM (1,970 MiB visible to kernel) with zram active (1,477 MiB compressed):

- **Idle (IceWM + WebKitGTK AI panel + `llama-server` loaded via `mmap`)**: **481 MiB** used, **1,489 MiB** available, **0 MiB** swap used.
- **After AI generation + BM25 retrieval + saved app**: **484 MiB** used, **1,485 MiB** available, **0 MiB** swap used.
- Because the 1.05 GiB GGUF file is memory-mapped (`mmap`), Linux reclaims its page cache automatically when desktop apps need RAM. **2 GB holds comfortably** for the desktop, AI generation, and an open app.

### 3. Storage & Firmware

- **ISO size**: **1.7 GB** (1,795,162,112 bytes).
- **Disk install**: `ia-installer` requires at least **8 GB** (20 GB recommended). A full install uses **~6.0 GB** (~2.45 GB rootfs + 1.05 GB model + 2.5 GB `/swapfile` for hibernation).
- **Firmware & Secure Boot**: tested in both **BIOS** (Syslinux) and **UEFI** (GRUB 2.12). Void's `BOOTX64.EFI` is not Microsoft-signed (no signed `shim`), so **Secure Boot must be disabled** for UEFI boot.
