#!/bin/bash
set -euo pipefail
export PATH="/tmp/xbps-static/usr/bin:/tmp/xbps-static/usr/sbin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
MODEL_PATH="/tmp/azatoth-cache/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-Q4_K_M.gguf"
OUT_DIR="/workspace/livraison/azatoth-0.1.5-mini"
OUT_ISO="$OUT_DIR/azatoth-0.1.5-mini.iso"
MKLIVE_DIR="/tmp/azatoth-mklive"
mkdir -p "$OUT_DIR"
rm -rf "$MKLIVE_DIR"
cp -a /tmp/void-mklive "$MKLIVE_DIR"
python3 /workspace/azatoth/patch-mklive.py "$MKLIVE_DIR/mklive.sh" "$MODEL_PATH"
PKGS="dracut iproute2 eudev runit-void kbd shadow sudo procps-ng util-linux coreutils bash dash grep sed gawk findutils tar gzip xz kmod acpid glibc-locales tzdata less which file diffutils e2fsprogs dosfstools ntfs-3g parted squashfs-tools grub grub-x86_64-efi efibootmgr os-prober curl xterm xorg-minimal xinit xauth setxkbmap xclip xdotool xrandr xrdb mesa-dri xf86-video-vesa xf86-video-fbdev xf86-video-intel xf86-video-amdgpu xf86-video-qxl xf86-input-libinput linux-firmware-amd linux-firmware-intel icewm pcmanfm lite-xl parcellite libwebkit2gtk41 gtk+3 dejavu-fonts-ttf adwaita-icon-theme hicolor-icon-theme libgomp openssl zstd zlib dbus dbus-x11 shared-mime-info"
IGNORES="wifi-firmware ipw2100-firmware ipw2200-firmware zd1211-firmware b43-fwcutter wpa_supplicant iw python3 man-pages mdocml linux-firmware linux-firmware-network linux-firmware-nvidia linux-firmware-broadcom linux-firmware-qualcomm alsa-firmware sof-firmware"
cd "$MKLIVE_DIR"
sudo env PATH="$PATH" ./mklive.sh \
  -a x86_64 \
  -b base-minimal \
  -r https://repo-default.voidlinux.org/current \
  -c /tmp/azatoth-xbps-cache \
  -H /tmp/azatoth-xbps-host-cache \
  -T "Azatoth 0.1.5 mini" \
  -k fr \
  -l fr_FR.UTF-8 \
  -C "live.user=ia live.autologin quiet" \
  -v linux-lts \
  -s xz \
  -p "$PKGS" \
  -g "$IGNORES" \
  -S "dbus acpid" \
  -I /workspace/azatoth/overlay \
  -x /workspace/azatoth/postsetup.sh \
  -o "$OUT_ISO"
sudo chown box:box "$OUT_ISO"
(cd "$OUT_DIR" && sha256sum azatoth-0.1.5-mini.iso > azatoth-0.1.5-mini.iso.sha256)
ls -lh "$OUT_ISO"
cat "$OUT_ISO.sha256"
