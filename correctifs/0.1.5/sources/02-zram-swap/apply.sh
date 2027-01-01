#!/bin/sh
# Correctif 02 : zram (swap compresse en RAM) + fichier d'echange de secours sur AZATOTH_DATA
PATH=/usr/bin:/usr/sbin:/bin:/sbin
export PATH
ICI=$(cd "$(dirname "$0")" && pwd)

dire() { echo "[correctif 02] $*"; }
erreur() { echo "[correctif 02] ERREUR : $*" >&2; exit 1; }

[ "$(id -u)" -eq 0 ] || erreur "lancez ce script en root : sudo sh apply.sh"
[ -f "$ICI/files/azatoth-swap" ] || erreur "fichier files/azatoth-swap manquant"
[ -f /etc/rc.local ] || erreur "/etc/rc.local introuvable (ce n'est pas un systeme Azatoth ?)"

install -m 0755 "$ICI/files/azatoth-swap" /usr/local/bin/azatoth-swap || erreur "copie impossible"
dire "Script /usr/local/bin/azatoth-swap installe."

if grep -q 'azatoth-swap' /etc/rc.local; then
  dire "Demarrage automatique deja configure dans /etc/rc.local."
else
  cp -p /etc/rc.local /etc/rc.local.avant-correctif-02 2>/dev/null || true
  cat >> /etc/rc.local <<'EOF'

# Correctif 02 : zram + fichier d'echange de secours sur AZATOTH_DATA
if [ -x /usr/local/bin/azatoth-swap ]; then
  /usr/local/bin/azatoth-swap >/dev/null 2>&1 || true
fi
EOF
  dire "Demarrage automatique ajoute dans /etc/rc.local."
fi
chmod 0755 /etc/rc.local
sh -n /etc/rc.local || erreur "/etc/rc.local contient une erreur de syntaxe"

dire "Activation immediate..."
/usr/local/bin/azatoth-swap || true
dire "Etat du swap :"
cat /proc/swaps
dire "TERMINE. Journal : /var/log/azatoth-swap.log"
exit 0
