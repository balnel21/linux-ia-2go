#!/bin/bash
set -euo pipefail
ROOTFS="$1"
echo "[postsetup] Azatoth 0.1.5 mini — rootfs: $ROOTFS"

# 1. Copier l'interface web
mkdir -p "$ROOTFS/usr/share/azatoth/web"
cp -a /workspace/azatoth/web/* "$ROOTFS/usr/share/azatoth/web/"

# 2. Copier llama-server et ses backends CPU dynamiques (AVX2 + fallback x64/SSE4.2)
mkdir -p "$ROOTFS/opt/azatoth/llama"
LLAMA_SRC="/tmp/azatoth-cache/llama-bin"
cp -a "$LLAMA_SRC/llama-server" "$ROOTFS/opt/azatoth/llama/"
cp -a "$LLAMA_SRC"/libllama.so* "$LLAMA_SRC"/libllama-server-impl.so* "$LLAMA_SRC"/libllama-common.so* "$ROOTFS/opt/azatoth/llama/" 2>/dev/null || true
cp -a "$LLAMA_SRC"/libggml.so* "$LLAMA_SRC"/libggml-base.so* "$LLAMA_SRC"/libmtmd.so* "$ROOTFS/opt/azatoth/llama/" 2>/dev/null || true
for arch in x64 sse42 sandybridge ivybridge haswell piledriver alderlake icelake skylakex zen4; do
  cp -a "$LLAMA_SRC/libggml-cpu-${arch}.so" "$ROOTFS/opt/azatoth/llama/" 2>/dev/null || true
done
chmod +x "$ROOTFS/opt/azatoth/llama/llama-server"

# 3. Compiler azatoth-view et azatoth-server dans le chroot Void puis retirer les outils de dev
cp /etc/resolv.conf "$ROOTFS/etc/resolv.conf" 2>/dev/null || true
cp /workspace/azatoth/src/azatoth-view.c /workspace/azatoth/src/azatoth-server.c "$ROOTFS/tmp/"

export PATH="/tmp/xbps-static/usr/bin:/tmp/xbps-static/usr/sbin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
XBPS_ARCH=x86_64 xbps-install -y -r "$ROOTFS" -R https://repo-default.voidlinux.org/current \
  gcc pkg-config libwebkit2gtk41-devel gtk+3-devel libX11-devel

chroot "$ROOTFS" /bin/sh -e -c '
  gcc -O2 -pthread -o /usr/local/bin/azatoth-server /tmp/azatoth-server.c -lm
  gcc -O2 -o /usr/local/bin/azatoth-view /tmp/azatoth-view.c $(pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1 x11)
  strip /usr/local/bin/azatoth-server /usr/local/bin/azatoth-view
  chmod 755 /usr/local/bin/azatoth-server /usr/local/bin/azatoth-view
'

# Retirer les paquets de compilation pour garder l'ISO sans outils de dev
XBPS_ARCH=x86_64 xbps-remove -Ry -r "$ROOTFS" gcc pkg-config libwebkit2gtk41-devel gtk+3-devel libX11-devel || true
XBPS_ARCH=x86_64 xbps-remove -Ooy -r "$ROOTFS" || true
rm -f "$ROOTFS/tmp/azatoth-view.c" "$ROOTFS/tmp/azatoth-server.c"

# 4. Secure Boot : signer le noyau Linux et préparer les binaires UEFI signés pour l'installateur
MOK_KEY="/workspace/azatoth-keys/azatoth-mok.key"
MOK_CRT="/workspace/azatoth-keys/azatoth-mok.crt"
MOK_CER="/workspace/azatoth-keys/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"
if [ ! -f "$MOK_KEY" ] || [ ! -f "$MOK_CRT" ] || [ ! -f "$MOK_CER" ]; then
  echo "[postsetup] ERREUR: clés MOK introuvables dans /workspace/azatoth-keys/" >&2
  exit 1
fi

for vml in "$ROOTFS"/boot/vmlinuz-*; do
  [ -f "$vml" ] || continue
  echo "[postsetup] Signature Secure Boot du noyau : $vml"
  sbsign --key "$MOK_KEY" --cert "$MOK_CRT" --output "${vml}.signed" "$vml"
  mv -f "${vml}.signed" "$vml"
  sbverify --cert "$MOK_CRT" "$vml"
done

SB_TMP="$(mktemp -d)"
SB_DST="$ROOTFS/usr/share/azatoth/secureboot"
mkdir -p "$SB_DST"
cp -f /usr/lib/shim/shimx64.efi.signed "$SB_DST/shimx64.efi"
cp -f /usr/lib/shim/mmx64.efi.signed "$SB_DST/mmx64.efi"
cp -f "$MOK_CER" "$SB_DST/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"

cat > $SB_TMP/sbat.csv <<'SBAT_EOF'
sbat,1,SBAT Version,sbat,1,https://github.com/rhboot/shim/blob/main/SBAT.md
grub,7,Free Software Foundation,grub,2.12,https://www.gnu.org/software/grub/
grub.azatoth,1,Azatoth,grub2,2.12-azatoth-0.1.5,https://github.com/balnel21/distro-linux-ia
SBAT_EOF

cat > $SB_TMP/installed-grub.cfg <<'GRUB_EOF'
search --no-floppy --label --set=root AZATOTH
if [ -f ($root)/boot/grub/grub.cfg ]; then
    configfile ($root)/boot/grub/grub.cfg
else
    search --no-floppy --file --set=root /boot/grub/grub.cfg
    configfile ($root)/boot/grub/grub.cfg
fi
GRUB_EOF

GRUB_MODS="all_video boot btrfs cat chain configfile cpuid echo efifwsetup efi_gop efi_uga ext2 fat font gfxmenu gfxterm gzio halt hfsplus iso9660 jpeg linux loadenv loopback ls lsefi minicmd normal ntfs part_gpt part_msdos play png probe reboot reiserfs search search_fs_file search_fs_uuid search_label sleep test true udf usb usb_keyboard usbms video_bochs video_cirrus video_fb"
AVAIL_MODS=""
for m in $GRUB_MODS; do
  [ -f "/usr/lib/grub/x86_64-efi/${m}.mod" ] && AVAIL_MODS="$AVAIL_MODS $m"
done

grub-mkstandalone \
  --directory=/usr/lib/grub/x86_64-efi \
  --format=x86_64-efi \
  --sbat=$SB_TMP/sbat.csv \
  --modules="$AVAIL_MODS" \
  --output=$SB_TMP/grub-installed.efi \
  "boot/grub/grub.cfg=$SB_TMP/installed-grub.cfg"

sbsign --key "$MOK_KEY" --cert "$MOK_CRT" \
  --output "$SB_DST/grubx64.efi" \
  $SB_TMP/grub-installed.efi
sbverify --cert "$MOK_CRT" "$SB_DST/grubx64.efi"
rm -rf "$SB_TMP"

# 5. Choisir un thème IceWM propre disponible
for t in Azatoth/default.theme CrystalBlue/default.theme Infadel2/default.theme Iced/default.theme default/default.theme; do
  if [ -f "$ROOTFS/usr/share/icewm/themes/$t" ]; then
    echo "Theme=\"$t\"" > "$ROOTFS/etc/skel/.icewm/theme"
    echo "[postsetup] IceWM theme: $t"
    break
  fi
done

# 6. Locales fr / en / es uniquement
if [ -f "$ROOTFS/etc/default/libc-locales" ]; then
  sed -i 's/^\([^#]\)/#\1/' "$ROOTFS/etc/default/libc-locales"
  sed -i -E 's/^#(fr_FR\.UTF-8|en_US\.UTF-8|es_ES\.UTF-8)/\1/' "$ROOTFS/etc/default/libc-locales"
  chroot "$ROOTFS" env -i PATH=/usr/bin:/usr/sbin:/bin:/sbin xbps-reconfigure -f glibc-locales || true
fi

chown -R root:root "$ROOTFS/etc/sudoers.d" "$ROOTFS/etc/profile.d" "$ROOTFS/etc/skel" "$ROOTFS/usr/local/bin" "$ROOTFS/etc/rc.local" 2>/dev/null || true
chmod 0750 "$ROOTFS/etc/sudoers.d" 2>/dev/null || true
chmod 0440 "$ROOTFS/etc/sudoers.d/azatoth-installer" 2>/dev/null || true
chmod 0755 "$ROOTFS"/usr/local/bin/* 2>/dev/null || true

# 7. Branding Azatoth 0.1.5 mini
echo "azatoth" > "$ROOTFS/etc/hostname"
echo "Azatoth 0.1.5 mini (\l)" > "$ROOTFS/etc/issue"

# 8. Alléger l'image : supprimer docs, man, info, headers, locales inutiles, caches
rm -rf "$ROOTFS/usr/share/man" "$ROOTFS/usr/share/doc" "$ROOTFS/usr/share/info" \
       "$ROOTFS/usr/share/gtk-doc" "$ROOTFS/usr/include" "$ROOTFS/var/cache/xbps"/*
if [ -d "$ROOTFS/usr/share/locale" ]; then
  find "$ROOTFS/usr/share/locale" -mindepth 1 -maxdepth 1 \
    ! -name 'fr' ! -name 'fr_*' ! -name 'en' ! -name 'en_*' ! -name 'es' ! -name 'es_*' \
    ! -name 'locale.alias' -exec rm -rf {} +
fi

# Vérification rapide des binaires clés
ls -lh "$ROOTFS/usr/local/bin/azatoth-server" "$ROOTFS/usr/local/bin/azatoth-view" "$ROOTFS/opt/azatoth/llama/llama-server" "$SB_DST/grubx64.efi"
if [ -x "$ROOTFS/usr/bin/python3" ]; then
  echo "[postsetup] ATTENTION: python3 présent dans le rootfs"
else
  echo "[postsetup] OK: aucun python3 dans le rootfs"
fi
