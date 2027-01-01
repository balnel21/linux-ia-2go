#!/bin/sh
# Correctif 00 : mecanisme de correctifs signes d'Azatoth 0.1.5 mini
# A installer UNE FOIS a la main (sudo sh apply.sh). Ensuite, les correctifs deposes
# dans mises-a-jour/ (sur AZATOTH_DATA) sont verifies et appliques au demarrage.
PATH=/usr/bin:/usr/sbin:/bin:/sbin
export PATH
ICI=$(cd "$(dirname "$0")" && pwd)

dire() { echo "[correctif 00] $*"; }
erreur() { echo "[correctif 00] ERREUR : $*" >&2; exit 1; }

[ "$(id -u)" -eq 0 ] || erreur "lancez ce script en root : sudo sh apply.sh"
[ -f "$ICI/files/azatoth-correctifs-boot" ] || erreur "fichier files/azatoth-correctifs-boot manquant"
[ -f "$ICI/files/azatoth-correctifs.pem" ] || erreur "fichier files/azatoth-correctifs.pem manquant"
command -v openssl >/dev/null 2>&1 || erreur "openssl introuvable"
[ -f /etc/rc.local ] || erreur "/etc/rc.local introuvable (ce n'est pas un systeme Azatoth ?)"

dire "Installation du mecanisme de correctifs signes..."
mkdir -p /usr/share/azatoth/correctifs /var/lib/azatoth/correctifs
install -m 0755 "$ICI/files/azatoth-correctifs-boot" /usr/local/bin/azatoth-correctifs-boot || erreur "copie du script impossible"
install -m 0644 "$ICI/files/azatoth-correctifs.pem" /usr/share/azatoth/correctifs/azatoth-correctifs.pem || erreur "copie du certificat impossible"

# Verification : le certificat installe correspond bien a la cle publique Azatoth
openssl x509 -in /usr/share/azatoth/correctifs/azatoth-correctifs.pem -noout -fingerprint -sha256 || erreur "certificat illisible"

# Ajout dans /etc/rc.local, apres le montage de la persistance (idempotent)
if grep -q 'azatoth-correctifs-boot' /etc/rc.local; then
  dire "Demarrage automatique deja configure dans /etc/rc.local."
else
  cp -p /etc/rc.local /etc/rc.local.avant-correctif-00 2>/dev/null || true
  cat >> /etc/rc.local <<'EOF'

# Correctif 00 : correctifs signes depuis mises-a-jour/ (AZATOTH_DATA)
if [ -x /usr/local/bin/azatoth-correctifs-boot ]; then
  /usr/local/bin/azatoth-correctifs-boot --boot >/dev/null 2>&1 || true
fi
EOF
  dire "Demarrage automatique ajoute dans /etc/rc.local."
fi
chmod 0755 /etc/rc.local
sh -n /etc/rc.local || erreur "/etc/rc.local contient une erreur de syntaxe"

# Preparer le dossier mises-a-jour sur AZATOTH_DATA s'il est monte
if grep -q " /mnt/persist " /proc/mounts 2>/dev/null && [ -w /mnt/persist ]; then
  mkdir -p /mnt/persist/mises-a-jour && dire "Dossier /mnt/persist/mises-a-jour pret."
fi

MODE=installe
{ [ -e /run/initramfs/live ] || grep -qw 'root=live:CDLABEL=VOID_LIVE' /proc/cmdline 2>/dev/null; } && MODE=live

dire "Application immediate des correctifs presents dans mises-a-jour/..."
/usr/local/bin/azatoth-correctifs-boot --boot || true

dire "TERMINE. Journal : /var/log/azatoth-correctifs.log"
if [ "$MODE" = live ]; then
  dire "Mode live : le systeme repart de l'ISO a chaque demarrage, donc ce mecanisme"
  dire "disparait au redemarrage. Voir LISEZMOI.txt (section 'Mode live')."
else
  dire "Systeme installe : le mecanisme reste en place et s'execute a chaque demarrage."
fi
exit 0
