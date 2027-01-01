# Installation Guide — Azatoth 0.1.5 mini

**Azatoth 0.1.5 mini** is a minimal offline Linux live system (Void Linux + IceWM) with a French web-coding AI (**LFM3 1.7B Frontend Coder heretic**, powered by `llama.cpp`), designed to run **100% offline** on PCs with **2 GB of RAM** (using zram).

## Requirements

> See also the detailed [System Requirements (EN)](SYSTEM-REQUIREMENTS-AZATOTH-EN.md) with measured AI speeds.

- A **64-bit (x86_64)** PC with at least **2 GB of RAM** (BIOS or UEFI).
- A USB stick of at least **4 GB** (8 GB or 16 GB recommended with persistence). **All data on the stick will be erased.**
- About **2 GB** of free disk space to download the ISO.

## 1. Download and verify the ISO

Two options, both give exactly the same ISO:

- **MEGA, single file**: [azatoth-0.1.5-mini.iso on MEGA](https://mega.nz/#!K1IUFRzQ!VHP8SPGVIqLHt1VRIwelji5XhvWXQiT25ny2-icxPb8), folder **"Mini IA Code"**. Nothing to reassemble.
- **GitHub, 2 parts**: [release azatoth-0.1.5-mini](https://github.com/balnel21/linux-ia-2go/releases/tag/azatoth-0.1.5-mini). Download into the same folder:
  - `azatoth-0.1.5-mini.iso.001` and `azatoth-0.1.5-mini.iso.002`
  - `assembler-azatoth-0.1.5-mini.bat` (Windows) or `assembler-azatoth-0.1.5-mini.sh` (Linux / macOS)
  - `azatoth-0.1.5-mini.iso.sha256`

### Reassemble the parts (GitHub download)

- **Windows**: double-click `assembler-azatoth-0.1.5-mini.bat`. It joins the two parts, checks the SHA-256 and prints **OK** or **ERREUR**.
- **Linux / macOS**: in a terminal, in the folder containing the parts:
  ```bash
  sh assembler-azatoth-0.1.5-mini.sh
  ```

You get `azatoth-0.1.5-mini.iso` (1,804,861,440 bytes).

### Verify the ISO (optional if the assembler printed OK)

- **Windows**: `certutil -hashfile azatoth-0.1.5-mini.iso SHA256`
- **Linux / macOS**:
  ```bash
  sha256sum -c azatoth-0.1.5-mini.iso.sha256
  ```

Expected SHA-256: `4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8`.

## 2. Write the ISO to USB with Rufus

### Option A: Simple live USB (no persistence)

1. Download **Rufus** from https://rufus.ie and open it.
2. Select your USB stick under **Device**.
3. Click **SELECT** and pick `azatoth-0.1.5-mini.iso`.
4. Click **START** and choose **Write in DD Image mode** (or ISO).
5. Wait until done. In simple mode, projects are not kept after shutdown.

### Option B: USB persistence (label `AZATOTH_DATA`)

To keep your saved apps, documents, trash, and keyboard layout across reboots:

1. Flash `azatoth-0.1.5-mini.iso` to the USB stick with Rufus (DD mode).
2. In the remaining unallocated space on the USB stick (using Windows *Disk Management* or Linux *GParted*), create a **FAT32** or **ext4** partition with the exact volume label **`AZATOTH_DATA`**.
   - *Alternative (ISO mode)*: place an ext4 image file named `azatoth-persist.img` at the root of the USB stick.
3. On boot, Azatoth automatically mounts `AZATOTH_DATA` (or `azatoth-persist.img`) and binds `Projets` (apps, `Documents`, `Corbeille`, keyboard setting).

## 3. Boot from USB

1. Reboot your PC and open the boot menu (typically **F12**, **F8**, **F11**, **Esc**, or **F2**).
2. Select your USB stick (supports both **BIOS** and **UEFI**; works with **Secure Boot enabled or disabled** — see Section 3b below).
3. In the boot menu:
   - **Azatoth 0.1.5 mini**: boots straight into the IceWM desktop with the AI panel docked on the left third.
   - **Installer Azatoth 0.1.5 mini sur ce PC**: launches the disk installer directly.

## 3b. Boot with Secure Boot enabled (one time only)

Azatoth 0.1.5 mini includes a **Microsoft-signed shim** and an **Azatoth MOK signing key** (`ENROLL_THIS_KEY_IN_MOKMANAGER.cer`) that signs GRUB and the Linux kernel. **You do not need to disable Secure Boot.**

On the **very first boot** with Secure Boot enabled, a blue **MokManager** screen appears once to enroll the Azatoth key:

1. On the blue **"Verification failed: (0x1A) Security Violation"** screen, press **Enter** (*OK*).
2. On **"Press any key to perform MOK management"**, press a key within 10 seconds.
3. Choose **Enroll key from disk** and press **Enter**.
4. Select the **`AZATOTH_EFI`** volume, then **`ENROLL_THIS_KEY_IN_MOKMANAGER.cer`**.
5. Choose **Continue**, then **Yes** to confirm (subject: `CN=Azatoth Secure Boot MOK`, SHA-1 fingerprint shown: `E6 DB B3 C3 EE A8 A9 10 5F B6 79 2A A2 03 99 39 75 68 69 30`).
6. Choose **Reboot**: the PC restarts straight into Azatoth 0.1.5 mini with **Secure Boot still enabled**.

This is needed **only once per PC**: it is remembered for both the USB stick and the installed system, and Windows keeps booting normally.

## 4. Install to disk (two modes)

Launch the installer from the boot menu or via the **« Installer sur le disque »** desktop icon:

1. **Install alongside Windows (dual boot)**:
   - Shrinks the Windows NTFS partition to make room for Azatoth (minimum 8 GB, 20 GB recommended).
   - Configures GRUB with entries for both **Azatoth 0.1.5 mini** and **Windows**.
   - *Important*: back up your data first, disable BitLocker and Windows *Fast Startup*, and shut down Windows completely. Windows may run `chkdsk` on first boot after resizing — this is normal and your files remain intact.
2. **Use entire disk**:
   - Erases the target disk and installs Azatoth alone (BIOS and UEFI supported).

Default installed account: user `ia`, password `live` (auto-login to desktop).

## 5. Everyday features

- **Fixed AI panel (left third)**: describe a web app in French, click **Tester** to open it in a window on the right, **Enregistrer** (`Ctrl+S`) to save it to the Desktop, or **Copier** to **Lite XL**. Generated HTML/JS is automatically checked (syntax + runtime) with one automatic self-fix retry on error.
- **Keyboard layout**: **FR / US / ES** buttons in the AI panel or **Alt+Shift** (persisted).
- **Word processor (Traitement de texte)**: **Nouveau**, **Ouvrir**, **Enregistrer** (`Ctrl+S`), **Transformer en application**, **Copier**, **Coller**, **Fermer**.
- **Desktop folders**: `Applications`, `Documents`, `Corbeille`.
- **Power menu & hibernation**:
  - Available from the Start menu or the taskbar power icon: **Éteindre** (Shut down), **Redémarrer** (Reboot, both with confirmation) and **Mise en veille prolongée** (Hibernate).
  - In **live USB mode**, hibernation is greyed out (*"Disponible après installation"*).
  - On an **installed system**, the installer automatically creates a **2.5 GB `/swapfile`**, adds it to `/etc/fstab`, enables the `dracut` `resume` module, and sets `resume=` / `resume_offset=` in GRUB for `zzz -Z`.

## Known issues

- Tested in QEMU (2 GB RAM, BIOS and UEFI) only; not yet tested on real hardware.
- Hibernation (`zzz -Z`) configuration is created automatically on installed systems, but full hibernate-and-resume cycle was not tested in QEMU.
- After an alongside-Windows install, Windows may run `chkdsk` on first boot.


## What's new in Azatoth 0.1.5 mini

- **Persistent discussion history**: auto-saved as JSON in `/home/ia/Projets/.discussions/` (persists via `AZATOTH_DATA` or disk install). Compact **Discussions** drawer: New, Open, Rename, Archive, Delete (to Trash).
- **AI context memory**: **+ Ajouter à la mémoire** button on messages and editable **Mémoire** panel (`/home/ia/Projets/.memoire.txt`, capped at ~300 tokens). Context memory only (not retraining).
- **Fast BM25 retrieval & Code library**: sub-millisecond keyword search over past discussions, summaries, and saved apps (e.g. *"refais une appli comme Compteur"*) with zero latency overhead.
- **KV prefix cache & idle auto-summaries**: stable system+memory prefix cached in RAM and persisted to disk (`--slot-save-path`), plus background summaries of archived discussions when idle (cancelled immediately when you type).

## What's New in Azatoth 0.1.5 mini

- **UEFI Secure Boot support**: no need to disable Secure Boot in BIOS/UEFI. Full chain: **Microsoft-signed shim (UEFI CA 2011 & 2023) → standalone GRUB 2.12 (SBAT `grub,7`, Azatoth MOK-signed) → Void Linux kernel (Azatoth MOK-signed)**, on both the live USB and installed disk (including Windows dual-boot).
- **One-time MOK key enrollment**: public certificate `ENROLL_THIS_KEY_IN_MOKMANAGER.cer` included on the ISO root, EFI partition (`AZATOTH_EFI`), and this repository (SHA-256 fingerprint: `6D:3E:A7:E6:E0:9F:7E:43:21:32:C5:E9:5A:FF:51:07:87:B5:5B:9A:EC:F7:5F:EE:E4:FD:12:27:53:F0:E5:38`).


## Patches (correctifs)

0.1.5 is the last major version of the 2 GB line; it is maintained through signed patches. See [`correctifs/0.1.5/README-EN.txt`](correctifs/0.1.5/README-EN.txt) and the [README](README.md#english).
