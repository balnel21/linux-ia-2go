#!/bin/bash
# remaster.sh — remastérise une ISO live Azatoth (Void) ou Mini IA Code (Debian)
# sans tout reconstruire : extraction, modifications, recompression, réécriture
# de l'ISO en rejouant le démarrage d'origine (BIOS + UEFI + Secure Boot).
set -eu
export LC_ALL=C

usage() {
  cat <<'EOF'
Usage : remaster.sh <input.iso> <output.iso> [options]

Options :
  --overlay DIR          dossier copié (cp -a) à la racine du système live
                         (ex. DIR/etc/remaster-test -> /etc/remaster-test)
  --iso-overlay DIR      dossier copié à la racine de l'ISO (hors squashfs),
                         ex. pour remplacer un modèle dans /models ou /modeles
  --chroot-script FILE   script bash exécuté en chroot dans le système live
                         (avec /proc, /sys, /dev, /dev/pts montés)
  --label LABEL          nouveau nom de volume ISO (Azatoth : met aussi à jour
                         root=live:CDLABEL=... dans les menus de démarrage)
  --fast                 compression gzip au lieu de xz (tests rapides, ISO plus grosse)
  --workdir DIR          dossier de travail (défaut : à côté de l'ISO de sortie)
  --keep-work            conserve le dossier de travail
  -h, --help             cette aide

Dispositions reconnues automatiquement :
  Azatoth        : /LiveOS/squashfs.img -> LiveOS/rootfs.img (ext3)
  Mini IA Code   : /live/filesystem.squashfs (racine directement)
EOF
}

msg()  { echo "[remaster] $*"; }
warn() { echo "[remaster] ATTENTION : $*" >&2; }
die()  { echo "[remaster] ERREUR : $*" >&2; exit 1; }

[ $# -ge 1 ] || { usage; exit 1; }
case "$1" in -h|--help) usage; exit 0;; esac
[ $# -ge 2 ] || { usage; exit 1; }

ORIG_ARGS=("$@")
IN="$1"; OUT="$2"; shift 2
OVERLAY=""; ISO_OVERLAY=""; CHROOT_SCRIPT=""; LABEL=""; FAST=0; WORKBASE=""; KEEP=0
while [ $# -gt 0 ]; do
  case "$1" in
    --overlay)       [ $# -ge 2 ] || die "--overlay attend un dossier"; OVERLAY="$2"; shift 2;;
    --iso-overlay)   [ $# -ge 2 ] || die "--iso-overlay attend un dossier"; ISO_OVERLAY="$2"; shift 2;;
    --chroot-script) [ $# -ge 2 ] || die "--chroot-script attend un fichier"; CHROOT_SCRIPT="$2"; shift 2;;
    --label)         [ $# -ge 2 ] || die "--label attend un nom"; LABEL="$2"; shift 2;;
    --fast)          FAST=1; shift;;
    --workdir)       [ $# -ge 2 ] || die "--workdir attend un dossier"; WORKBASE="$2"; shift 2;;
    --keep-work)     KEEP=1; shift;;
    -h|--help)       usage; exit 0;;
    *) die "option inconnue : $1 (voir --help)";;
  esac
done

# --- droits root (extraction des périphériques, montage, chroot) -------------
if [ "$(id -u)" -ne 0 ]; then
  if command -v sudo >/dev/null 2>&1 && sudo -n true 2>/dev/null; then
    msg "Relance en root via sudo..."
    exec sudo -E -- "$0" "${ORIG_ARGS[@]}"
  fi
  die "ce script doit être lancé en root (ou avec sudo)."
fi

# --- vérifications -----------------------------------------------------------
for t in xorriso unsquashfs mksquashfs sha256sum mount umount; do
  command -v "$t" >/dev/null 2>&1 || die "outil manquant : $t"
done
[ -f "$IN" ] || die "ISO d'entrée introuvable : $IN"
IN="$(readlink -f "$IN")"
OUT_DIR="$(dirname "$OUT")"; mkdir -p "$OUT_DIR"
OUT="$(readlink -f "$OUT_DIR")/$(basename "$OUT")"
[ "$IN" != "$OUT" ] || die "l'ISO de sortie doit être différente de l'ISO d'entrée."
[ -z "$OVERLAY" ] || [ -d "$OVERLAY" ] || die "overlay introuvable : $OVERLAY"
[ -z "$ISO_OVERLAY" ] || [ -d "$ISO_OVERLAY" ] || die "iso-overlay introuvable : $ISO_OVERLAY"
[ -z "$CHROOT_SCRIPT" ] || [ -f "$CHROOT_SCRIPT" ] || die "script chroot introuvable : $CHROOT_SCRIPT"
if [ -n "$LABEL" ]; then
  [ ${#LABEL} -le 32 ] || die "le nom de volume ISO est limité à 32 caractères."
fi
[ -n "$OVERLAY$ISO_OVERLAY$CHROOT_SCRIPT$LABEL" ] || [ $FAST = 1 ] || warn "aucune modification demandée : l'ISO sera seulement réécrite."

WORKBASE="${WORKBASE:-$(dirname "$OUT")}"
mkdir -p "$WORKBASE"
IN_KB=$(du -k "$IN" | cut -f1)
NEED_KB=$(( IN_KB * 3 + 3 * 1024 * 1024 ))
FREE_KB=$(df -Pk "$WORKBASE" | awk 'NR==2 {print $4}')
FREE_OUT_KB=$(df -Pk "$(dirname "$OUT")" | awk 'NR==2 {print $4}')
msg "Espace libre : $(( FREE_KB / 1024 )) Mio (travail), besoin estimé : $(( NEED_KB / 1024 )) Mio."
[ "$FREE_KB" -ge "$NEED_KB" ] || die "espace disque insuffisant dans $WORKBASE."
[ "$FREE_OUT_KB" -ge $(( IN_KB * 3 / 2 )) ] || die "espace disque insuffisant pour l'ISO de sortie."

WORK="$(mktemp -d "$WORKBASE/.remaster-XXXXXX")"
START=$(date +%s)
ROOTMNT=""   # racine du système live (dossier squashfs ou point de montage ext)
MOUNTED_EXT=0

cleanup() {
  rc=$?
  set +e
  if [ -n "$ROOTMNT" ]; then
    for m in dev/pts dev sys proc run; do
      mountpoint -q "$ROOTMNT/$m" && umount -l "$ROOTMNT/$m"
    done
    rm -f "$ROOTMNT/tmp/.remaster-chroot.sh" "$ROOTMNT/etc/resolv.conf.remaster-bak"
  fi
  if [ $MOUNTED_EXT = 1 ]; then
    mountpoint -q "$WORK/rootmnt" && umount "$WORK/rootmnt"
  fi
  if [ $KEEP = 1 ]; then
    echo "[remaster] Dossier de travail conservé : $WORK"
  else
    rm -rf "$WORK"
  fi
  if [ $rc -ne 0 ]; then echo "[remaster] Échec (code $rc)." >&2; fi
  exit $rc
}
trap cleanup EXIT
trap 'exit 130' INT TERM

# --- 1. extraction de l'ISO ---------------------------------------------------
msg "Extraction de l'ISO : $IN"
mkdir -p "$WORK/iso"
xorriso -osirrox on -indev "$IN" -extract / "$WORK/iso" >/dev/null 2>&1 || die "extraction de l'ISO impossible."
chmod -R u+w "$WORK/iso"
OLD_LABEL="$(xorriso -indev "$IN" -pvd_info 2>&1 | awk -F"'" '/^Volume id/ {print $2; exit}')"
msg "Nom de volume d'origine : $OLD_LABEL"

if [ -f "$WORK/iso/LiveOS/squashfs.img" ]; then
  KIND=azatoth; SQ_REL=LiveOS/squashfs.img
elif [ -f "$WORK/iso/live/filesystem.squashfs" ]; then
  KIND=debian; SQ_REL=live/filesystem.squashfs
else
  die "disposition inconnue : ni /LiveOS/squashfs.img (Azatoth) ni /live/filesystem.squashfs (Debian)."
fi
msg "Disposition détectée : $KIND (/$SQ_REL)"

# empreintes des fichiers de démarrage avant modification
boot_fingerprint() {
  ( cd "$WORK/iso" && find boot EFI efi isolinux -type f \( -iname '*vmlinuz*' -o -iname '*.efi' -o -iname 'initrd*' -o -iname '*.img' \) -print0 2>/dev/null | sort -z | xargs -0 -r sha256sum )
}
boot_fingerprint > "$WORK/boot-before.txt"

# --- 2. extraction du squashfs ------------------------------------------------
COMP="$(unsquashfs -s "$WORK/iso/$SQ_REL" | awk '/^Compression/ {print $2}')"
BLOCK="$(unsquashfs -s "$WORK/iso/$SQ_REL" | awk '/^Block size/ {print $3}')"
[ -n "$COMP" ] || die "impossible de lire la compression du squashfs."
msg "Squashfs d'origine : compression $COMP, blocs de $BLOCK octets."
msg "Extraction du squashfs..."
unsquashfs -q -no-progress -d "$WORK/sq" "$WORK/iso/$SQ_REL" >/dev/null || die "unsquashfs a échoué."

if [ "$KIND" = azatoth ]; then
  [ -f "$WORK/sq/LiveOS/rootfs.img" ] || die "LiveOS/rootfs.img absent du squashfs Azatoth."
  command -v resize2fs >/dev/null 2>&1 || die "outil manquant : resize2fs (e2fsprogs)"
  mkdir -p "$WORK/rootmnt"
  mount -o loop "$WORK/sq/LiveOS/rootfs.img" "$WORK/rootmnt" || die "montage de rootfs.img impossible."
  MOUNTED_EXT=1
  ROOTMNT="$WORK/rootmnt"
else
  ROOTMNT="$WORK/sq"
fi

# --- 3. overlay ---------------------------------------------------------------
if [ -n "$OVERLAY" ]; then
  if [ $MOUNTED_EXT = 1 ]; then
    OV_KB=$(du -sk "$OVERLAY" | cut -f1)
    AV_KB=$(df -Pk "$ROOTMNT" | awk 'NR==2 {print $4}')
    if [ $(( OV_KB + 64 * 1024 )) -gt "$AV_KB" ]; then
      GROW_MB=$(( (OV_KB - AV_KB) / 1024 + 256 ))
      msg "Agrandissement de rootfs.img de $GROW_MB Mio..."
      umount "$ROOTMNT"; MOUNTED_EXT=0
      truncate -s +${GROW_MB}M "$WORK/sq/LiveOS/rootfs.img"
      e2fsck -fy "$WORK/sq/LiveOS/rootfs.img" >/dev/null 2>&1 || true
      resize2fs "$WORK/sq/LiveOS/rootfs.img" >/dev/null || die "resize2fs a échoué."
      mount -o loop "$WORK/sq/LiveOS/rootfs.img" "$ROOTMNT"; MOUNTED_EXT=1
    fi
  fi
  msg "Copie de l'overlay $OVERLAY dans le système live..."
  cp -a --no-preserve=ownership "$OVERLAY/." "$ROOTMNT/" || die "copie de l'overlay impossible."
fi

# --- 4. script chroot ---------------------------------------------------------
if [ -n "$CHROOT_SCRIPT" ]; then
  msg "Exécution du script chroot $CHROOT_SCRIPT..."
  mkdir -p "$ROOTMNT/tmp" "$ROOTMNT/proc" "$ROOTMNT/sys" "$ROOTMNT/dev" "$ROOTMNT/run"
  cp "$CHROOT_SCRIPT" "$ROOTMNT/tmp/.remaster-chroot.sh"
  chmod 755 "$ROOTMNT/tmp/.remaster-chroot.sh"
  mount -t proc proc "$ROOTMNT/proc"
  mount -t sysfs sys "$ROOTMNT/sys"
  mount --bind /dev "$ROOTMNT/dev"
  mkdir -p "$ROOTMNT/dev/pts"
  mount --bind /dev/pts "$ROOTMNT/dev/pts" 2>/dev/null || mount -t devpts devpts "$ROOTMNT/dev/pts"
  chroot "$ROOTMNT" /bin/bash /tmp/.remaster-chroot.sh || die "le script chroot a échoué."
  for m in dev/pts dev sys proc; do mountpoint -q "$ROOTMNT/$m" && umount "$ROOTMNT/$m"; done
  rm -f "$ROOTMNT/tmp/.remaster-chroot.sh"
  msg "Script chroot terminé."
fi

# --- 5. recompression du squashfs --------------------------------------------
if [ $MOUNTED_EXT = 1 ]; then
  sync
  umount "$ROOTMNT"; MOUNTED_EXT=0
fi
ROOTMNT=""
if [ $FAST = 1 ]; then OUT_COMP=gzip; msg "Mode --fast : compression gzip (pour les tests)."; else OUT_COMP="$COMP"; fi
UNCOMP_KB=$(du -sxk "$WORK/sq" | cut -f1)
ROOTMNT=""
msg "Recompression du squashfs ($OUT_COMP)..."
rm -f "$WORK/iso/$SQ_REL"
mksquashfs "$WORK/sq" "$WORK/iso/$SQ_REL" -comp "$OUT_COMP" -b "$BLOCK" -noappend -no-progress >/dev/null \
  || die "mksquashfs a échoué."
rm -rf "$WORK/sq"

# --- 6. overlay ISO (hors squashfs) ------------------------------------------
if [ -n "$ISO_OVERLAY" ]; then
  msg "Copie de l'iso-overlay $ISO_OVERLAY à la racine de l'ISO..."
  cp -a --no-preserve=ownership "$ISO_OVERLAY/." "$WORK/iso/" || die "copie de l'iso-overlay impossible."
  ( cd "$ISO_OVERLAY" && find . \( -type f -o -type l \) -print ) > "$WORK/iso-overlay-list.txt"
fi

# --- 7. nom de volume ---------------------------------------------------------
NEW_LABEL="$OLD_LABEL"
if [ -n "$LABEL" ] && [ "$LABEL" != "$OLD_LABEL" ]; then
  NEW_LABEL="$LABEL"
  msg "Nouveau nom de volume : $NEW_LABEL"
  if [ -n "$OLD_LABEL" ]; then
    n=0
    while IFS= read -r -d '' f; do
      if grep -Iq "CDLABEL=$OLD_LABEL" "$f" 2>/dev/null; then
        sed -i "s|CDLABEL=$OLD_LABEL|CDLABEL=$NEW_LABEL|g" "$f"; echo "$f" >> "$WORK/label-list.txt"; n=$((n+1))
      fi
    done < <(find "$WORK/iso" -type f -size -2M -print0)
    msg "Références CDLABEL=$OLD_LABEL mises à jour dans $n fichier(s) de démarrage."
    if [ "$KIND" = azatoth ] && [ $n = 0 ]; then warn "aucune référence CDLABEL trouvée ; vérifiez le démarrage."; fi
  fi
fi

# --- 8. fichiers de contrôle (tailles, sommes) -------------------------------
LIVE_DIR="$(dirname "$SQ_REL")"
if [ -f "$WORK/iso/$LIVE_DIR/filesystem.size" ] && [ -n "${UNCOMP_KB:-}" ]; then
  echo $(( UNCOMP_KB * 1024 )) > "$WORK/iso/$LIVE_DIR/filesystem.size"
  msg "filesystem.size mis à jour."
fi
# sommes de contrôle présentes sur l'ISO
if [ -f "$WORK/iso/sha256sum.txt" ]; then
  msg "Recalcul de sha256sum.txt..."
  ( cd "$WORK/iso" && find . -type f ! -name sha256sum.txt ! -path './isolinux/boot.cat' ! -path './boot/isolinux/boot.cat' -print0 \
      | sort -z | xargs -0 sha256sum > "$WORK/sha.new" && mv "$WORK/sha.new" sha256sum.txt )
fi
if [ -f "$WORK/iso/md5sum.txt" ]; then
  msg "Recalcul de md5sum.txt..."
  ( cd "$WORK/iso" && find . -type f ! -name md5sum.txt ! -name boot.cat -print0 \
      | sort -z | xargs -0 md5sum > "$WORK/md5.new" && mv "$WORK/md5.new" md5sum.txt )
fi

# --- 9. avertissements Secure Boot -------------------------------------------
boot_fingerprint > "$WORK/boot-after.txt"
if ! cmp -s "$WORK/boot-before.txt" "$WORK/boot-after.txt"; then
  warn "des fichiers de démarrage (noyau, initrd, GRUB/shim EFI) ont changé :"
  diff "$WORK/boot-before.txt" "$WORK/boot-after.txt" | grep '^[<>]' >&2 || true
  if [ "$KIND" = azatoth ]; then
    warn "Azatoth : un nouveau noyau ou GRUB doit être signé avec la clé MOK Azatoth, sinon le Secure Boot refusera de démarrer :"
    warn "  sbsign --key /workspace/azatoth-keys/azatoth-mok.key --cert /workspace/azatoth-keys/azatoth-mok.crt --output boot/vmlinuz boot/vmlinuz"
    warn "  (GRUB : refaire grubx64.efi avec SBAT puis le signer ; ne jamais diffuser la clé privée.)"
  else
    warn "Debian : gardez le shim, GRUB et le noyau signés par Debian ; un noyau recompilé non signé casse le Secure Boot."
  fi
fi

# --- 10. reconstruction de l'ISO ---------------------------------------------
# On repart de l'ISO d'origine et on ne remplace que les fichiers modifiés :
# remplacer toute l'arborescence ferait perdre le catalogue de démarrage BIOS.
msg "Reconstruction de l'ISO (démarrage d'origine rejoué : BIOS + UEFI + hybride USB)..."
MAPS=( -map "$WORK/iso/$SQ_REL" "/$SQ_REL" )
add_map() { # chemin relatif ./xxx dans l'ISO extraite
  rel="${1#./}"
  [ -e "$WORK/iso/$rel" ] || [ -L "$WORK/iso/$rel" ] || return 0
  MAPS+=( -map "$WORK/iso/$rel" "/$rel" )
}
if [ -f "$WORK/iso-overlay-list.txt" ]; then
  while IFS= read -r f; do
    rel="${f#./}"
    case "$rel" in isolinux/boot.cat|boot/isolinux/boot.cat) warn "$rel est le catalogue de démarrage, ignoré."; continue;; esac
    add_map "$rel"
  done < "$WORK/iso-overlay-list.txt"
  # dossiers de l'iso-overlay : -map d'un dossier copie son contenu
fi
if [ -f "$WORK/label-list.txt" ]; then
  while IFS= read -r f; do add_map "${f#$WORK/iso/}"; done < "$WORK/label-list.txt"
fi
for c in sha256sum.txt md5sum.txt "$LIVE_DIR/filesystem.size" "$LIVE_DIR/filesystem.packages"; do
  [ -f "$WORK/iso/$c" ] && MAPS+=( -map "$WORK/iso/$c" "/$c" )
done
VOLID=()
[ "$NEW_LABEL" = "$OLD_LABEL" ] || VOLID=( -volid "$NEW_LABEL" )
rm -f "$WORK/out.iso"
xorriso -indev "$IN" -outdev "$WORK/out.iso" -boot_image any replay -changes_pending yes \
  "${VOLID[@]}" "${MAPS[@]}" -commit >/dev/null 2>"$WORK/xorriso.log" \
  || { grep -v '^xorriso : UPDATE' "$WORK/xorriso.log" >&2; die "xorriso a échoué."; }

# sommes de contrôle : recalculées à partir de l'ISO produite, puis réinjectées
if [ -f "$WORK/iso/sha256sum.txt" ] || [ -f "$WORK/iso/md5sum.txt" ]; then
  msg "Recalcul des sommes de contrôle à partir de l'ISO produite..."
  rm -rf "$WORK/chk" && mkdir -p "$WORK/chk"
  xorriso -osirrox on -indev "$WORK/out.iso" -extract / "$WORK/chk" >/dev/null 2>&1 || die "relecture de l'ISO impossible."
  CMAPS=()
  if [ -f "$WORK/chk/sha256sum.txt" ]; then
    ( cd "$WORK/chk" && find . -type f ! -name sha256sum.txt ! -name boot.cat ! -name '*box-store-snap-*' -print0 \
        | sort -z | xargs -0 sha256sum > sha256sum.txt )
    CMAPS+=( -map "$WORK/chk/sha256sum.txt" /sha256sum.txt )
  fi
  if [ -f "$WORK/chk/md5sum.txt" ]; then
    ( cd "$WORK/chk" && find . -type f ! -name md5sum.txt ! -name boot.cat ! -name '*box-store-snap-*' -print0 \
        | sort -z | xargs -0 md5sum > md5sum.txt )
    CMAPS+=( -map "$WORK/chk/md5sum.txt" /md5sum.txt )
  fi
  rm -f "$WORK/out2.iso"
  xorriso -indev "$WORK/out.iso" -outdev "$WORK/out2.iso" -boot_image any replay -changes_pending yes \
    "${CMAPS[@]}" -commit >/dev/null 2>"$WORK/xorriso.log" \
    || { grep -v '^xorriso : UPDATE' "$WORK/xorriso.log" >&2; die "xorriso a échoué (sommes de contrôle)."; }
  mv "$WORK/out2.iso" "$WORK/out.iso"
  rm -rf "$WORK/chk"
fi
rm -f "$OUT"
mv "$WORK/out.iso" "$OUT"
( cd "$(dirname "$OUT")" && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256" )
if [ -n "${SUDO_USER:-}" ]; then chown "$SUDO_USER:" "$OUT" "$OUT.sha256" 2>/dev/null || true; fi

# contrôle du démarrage rejoué
b1="$(xorriso -indev "$IN" -report_el_torito plain -report_system_area plain 2>/dev/null | grep -E 'Boot record|img path|img opts|System area summary|Partition offset' || true)"
b2="$(xorriso -indev "$OUT" -report_el_torito plain -report_system_area plain 2>/dev/null | grep -E 'Boot record|img path|img opts|System area summary|Partition offset' || true)"
if [ "$b1" = "$b2" ]; then msg "Démarrage : même configuration El Torito/hybride que l'ISO d'origine."; else warn "la configuration de démarrage diffère de l'originale :"; diff <(echo "$b1") <(echo "$b2") >&2 || true; fi

END=$(date +%s)
msg "Terminé en $(( END - START )) s."
msg "ISO : $OUT ($(stat -c %s "$OUT") octets)"
msg "SHA-256 : $(cut -d' ' -f1 "$OUT.sha256")  (écrit dans $OUT.sha256)"
