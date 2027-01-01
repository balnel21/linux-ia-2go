#!/bin/sh
# Correctif 01 : icones des boutons de la barre de titre IceWM (theme Azatoth)
# Fermer = croix rouge, agrandir, restaurer, reduire ; etats actif, inactif et survol.
PATH=/usr/bin:/usr/sbin:/bin:/sbin
export PATH
ICI=$(cd "$(dirname "$0")" && pwd)
THEME=/usr/share/icewm/themes/Azatoth

dire() { echo "[correctif 01] $*"; }
erreur() { echo "[correctif 01] ERREUR : $*" >&2; exit 1; }

[ "$(id -u)" -eq 0 ] || erreur "lancez ce script en root : sudo sh apply.sh"
[ -d "$ICI/files/theme" ] || erreur "dossier files/theme manquant"
[ -d "$THEME" ] || erreur "$THEME introuvable (ce n'est pas un systeme Azatoth ?)"

N=0
for f in "$ICI"/files/theme/*.xpm; do
  [ -f "$f" ] || continue
  install -m 0644 "$f" "$THEME/$(basename "$f")" || erreur "copie de $(basename "$f") impossible"
  N=$((N + 1))
done
[ "$N" -gt 0 ] || erreur "aucune icone trouvee"
dire "$N icones installees dans $THEME."

# Autoriser les images de survol (suffixe O) si le theme ne le fait pas deja
if ! grep -q '^RolloverButtonsSupported' "$THEME/default.theme" 2>/dev/null; then
  printf '\n# Correctif 01 : images de survol des boutons\nRolloverButtonsSupported=1\n' >> "$THEME/default.theme"
fi

# Recharger IceWM si une session graphique tourne
if pgrep -x icewm >/dev/null 2>&1 || pgrep -x icewm-session >/dev/null 2>&1; then
  for p in $(pgrep -x icewm); do kill -USR2 "$p" 2>/dev/null || true; done
  dire "IceWM recharge. Sinon, fermez puis rouvrez la session (ou redemarrez)."
else
  dire "Les icones apparaitront a la prochaine ouverture du bureau."
fi
dire "TERMINE : boutons de fenetre avec icones (croix rouge pour fermer)."
exit 0
