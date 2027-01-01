import sys, os
p, model = sys.argv[1], sys.argv[2]
txt = open(p).read()

# 1. Copy GGUF model directly into ISO /models/
needle = '    XORRISO_ARGS+=('
inject = '    mkdir -p "$IMAGEDIR/models"\n    cp -f "' + model + '" "$IMAGEDIR/models/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-Q4_K_M.gguf"\n'
assert needle in txt, 'XORRISO_ARGS needle not found'
txt = txt.replace(needle, inject + needle, 1)

# 2. Omit dracut network/autoinstaller modules
txt = txt.replace(
    '--force-add "vmklive autoinstaller" --omit systemd',
    '--force-add "vmklive" --omit "systemd network network-legacy autoinstaller"'
)

# 3. Add "Installer Azatoth 0.1.5 mini sur ce PC" entry to GRUB UEFI menu
grub_needle = '        write_entry "${ENTRY_TITLE}" "linux${id_sfx}" \\\n            "$BOOT_CMDLINE $cmdline" "$dtb"'
grub_add = grub_needle + '\n        write_entry "Installer Azatoth 0.1.5 mini sur ce PC" "install${id_sfx}" \\\n            "$BOOT_CMDLINE azatoth.install $cmdline" "$dtb"'
assert grub_needle in txt, 'grub write_entry needle not found'
txt = txt.replace(grub_needle, grub_add, 1)

# 4. Build UEFI efiboot.img with Secure Boot chain (Microsoft-signed shim + MokManager + MOK-signed standalone GRUB with SBAT)
start_m = '    # Create EFI vfat image.'
end_m = '    rm -rf "$GRUB_EFI_TMPDIR"'
i1 = txt.index(start_m)
i2 = txt.index(end_m) + len(end_m)
new_efi = '\n'.join([
    '    # Create EFI vfat image with Secure Boot (shim + mmx64 + MOK-signed GRUB with SBAT)',
    '    truncate -s 32M "$GRUB_DIR"/efiboot.img',
    '    "$VOIDTARGETDIR"/usr/bin/mkfs.vfat -F16 -S 512 -n "AZATOTH_EFI" "$GRUB_DIR/efiboot.img" >/dev/null 2>&1',
    '    mmd -i "$GRUB_DIR/efiboot.img" ::/EFI ::/EFI/BOOT',
    '    mkdir -p "$IMAGEDIR/EFI/BOOT"',
    '    # Keep 32-bit UEFI loader (unsigned, non-SB)',
    '    cp -a "$IMAGEDIR"/boot "$VOIDTARGETDIR"',
    '    xbps-uchroot "$VOIDTARGETDIR" grub-mkstandalone -- \\',
    '         --directory="/usr/lib/grub/i386-efi" \\',
    '         --format="i386-efi" \\',
    '         --output="/tmp/bootia32.efi" \\',
    '         "boot/grub/grub.cfg" || die "Failed to generate IA32 EFI loader"',
    '    mcopy -i "$GRUB_DIR/efiboot.img" "$VOIDTARGETDIR/tmp/bootia32.efi" "::/EFI/BOOT/BOOTIA32.EFI"',
    '    cp -f "$VOIDTARGETDIR/tmp/bootia32.efi" "$IMAGEDIR/EFI/BOOT/BOOTIA32.EFI"',
    '    # 64-bit UEFI Secure Boot chain: Microsoft-signed shim -> MOK-signed standalone GRUB (SBAT) -> MOK-signed vmlinuz',
    '    MOK_KEY="/workspace/azatoth-keys/azatoth-mok.key"',
    '    MOK_CRT="/workspace/azatoth-keys/azatoth-mok.crt"',
    '    MOK_CER="/workspace/azatoth-keys/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"',
    '    sbverify --cert "$MOK_CRT" "$BOOT_DIR/vmlinuz" || die "Live vmlinuz is not signed with Azatoth MOK!"',
    '    cat > /tmp/azatoth-live-sbat.csv <<SBAT_LIVE',
    'sbat,1,SBAT Version,sbat,1,https://github.com/rhboot/shim/blob/main/SBAT.md',
    'grub,7,Free Software Foundation,grub,2.12,https://www.gnu.org/software/grub/',
    'grub.azatoth,1,Azatoth,grub2,2.12-azatoth-0.1.5,https://github.com/balnel21/distro-linux-ia',
    'SBAT_LIVE',
    '    GRUB_MODS="all_video boot btrfs cat chain configfile cpuid echo efifwsetup efi_gop efi_uga ext2 fat font gfxmenu gfxterm gzio halt hfsplus iso9660 jpeg linux loadenv loopback ls lsefi minicmd normal ntfs part_gpt part_msdos play png probe reboot reiserfs search search_fs_file search_fs_uuid search_label sleep test true udf usb usb_keyboard usbms video_bochs video_cirrus video_fb"',
    '    AVAIL_MODS=""',
    '    for m in $GRUB_MODS; do [ -f "/usr/lib/grub/x86_64-efi/${m}.mod" ] && AVAIL_MODS="$AVAIL_MODS $m"; done',
    '    grub-mkstandalone \\',
    '         --directory=/usr/lib/grub/x86_64-efi \\',
    '         --format=x86_64-efi \\',
    '         --sbat=/tmp/azatoth-live-sbat.csv \\',
    '         --modules="$AVAIL_MODS" \\',
    '         --output=/tmp/azatoth-live-grubx64.efi \\',
    '         "boot/grub/grub.cfg=$GRUB_DIR/grub.cfg" || die "Failed to build live standalone GRUB"',
    '    sbsign --key "$MOK_KEY" --cert "$MOK_CRT" --output /tmp/azatoth-live-grubx64.efi.signed /tmp/azatoth-live-grubx64.efi || die "Failed to sign live GRUB"',
    '    sbverify --cert "$MOK_CRT" /tmp/azatoth-live-grubx64.efi.signed || die "Live GRUB signature verification failed"',
    '    mcopy -i "$GRUB_DIR/efiboot.img" /usr/lib/shim/shimx64.efi.signed "::/EFI/BOOT/BOOTX64.EFI"',
    '    mcopy -i "$GRUB_DIR/efiboot.img" /usr/lib/shim/mmx64.efi.signed "::/EFI/BOOT/mmx64.efi"',
    '    mcopy -i "$GRUB_DIR/efiboot.img" /tmp/azatoth-live-grubx64.efi.signed "::/EFI/BOOT/grubx64.efi"',
    '    mcopy -i "$GRUB_DIR/efiboot.img" "$MOK_CER" "::/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"',
    '    mcopy -i "$GRUB_DIR/efiboot.img" "$MOK_CER" "::/EFI/BOOT/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"',
    '    cp -f /usr/lib/shim/shimx64.efi.signed "$IMAGEDIR/EFI/BOOT/BOOTX64.EFI"',
    '    cp -f /usr/lib/shim/mmx64.efi.signed "$IMAGEDIR/EFI/BOOT/mmx64.efi"',
    '    cp -f /tmp/azatoth-live-grubx64.efi.signed "$IMAGEDIR/EFI/BOOT/grubx64.efi"',
    '    cp -f "$MOK_CER" "$IMAGEDIR/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"',
    '    cp -f "$MOK_CER" "$IMAGEDIR/EFI/BOOT/ENROLL_THIS_KEY_IN_MOKMANAGER.cer"',
    '    rm -f /tmp/azatoth-live-grubx64.efi /tmp/azatoth-live-grubx64.efi.signed /tmp/azatoth-live-sbat.csv',
    '    if [ -e "$VOIDTARGETDIR"/boot/memtest86+/memtest.efi ]; then',
    '        cp "$VOIDTARGETDIR"/boot/memtest86+/memtest.efi "$BOOT_DIR"',
    '    fi',
])
txt = txt[:i1] + new_efi + txt[i2:]
open(p, 'w').write(txt)

# 5. Add "Installer Azatoth 0.1.5 mini sur ce PC" entry to BIOS Syslinux menu
iso_cfg = os.path.join(os.path.dirname(p), 'isolinux', 'isolinux.cfg.in')
itxt = open(iso_cfg).read()
ineedle = 'LABEL linuxram'
iadd = '''LABEL install
MENU LABEL Installer Azatoth 0.1.5 mini sur ce PC
KERNEL /boot/vmlinuz
APPEND initrd=/boot/initrd root=live:CDLABEL=VOID_LIVE init=/sbin/init ro rd.luks=0 rd.md=0 rd.dm=0 loglevel=4 vconsole.unicode=1 vconsole.keymap=@@KEYMAP@@ locale.LANG=@@LOCALE@@ @@BOOT_CMDLINE@@ azatoth.install

LABEL linuxram'''
assert ineedle in itxt, 'isolinux needle not found'
itxt = itxt.replace(ineedle, iadd, 1)
open(iso_cfg, 'w').write(itxt)
print('PATCH_MKLIVE_OK')
