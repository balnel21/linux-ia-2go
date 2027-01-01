#!/bin/sh
export LANG=fr_FR.UTF-8
export LC_ALL=fr_FR.UTF-8
export XDG_CONFIG_HOME="$HOME/.config"
export XDG_DESKTOP_DIR="$HOME/Bureau"

mkdir -p "$HOME/Bureau" "$HOME/Projets/Documents" "$HOME/Projets/Corbeille"

# Disposition clavier (FR par défaut, bascule Alt+Maj)
KB="fr"
[ -r "$HOME/Projets/.keyboard" ] && KB=$(tr -dc 'a-z' < "$HOME/Projets/.keyboard")
case "$KB" in
  us) setxkbmap -layout us,fr,es -option grp:alt_shift_toggle ;;
  es) setxkbmap -layout es,fr,us -option grp:alt_shift_toggle ;;
  *)  setxkbmap -layout fr,us,es -option grp:alt_shift_toggle ;;
esac

# Presse-papier persistant
parcellite &

# Serveur UI local + moteur IA local
/usr/local/bin/azatoth-server >/tmp/azatoth-server.log 2>&1 &
/usr/local/bin/azatoth-start-ai >/tmp/llama-server.log 2>&1 &

# Bureau (PCManFM) + Panneau IA fixe sur le tiers gauche
(sleep 2 && pcmanfm --desktop) >/tmp/pcmanfm.log 2>&1 &
/usr/local/bin/azatoth-launch-panel >/tmp/azatoth-panel.log 2>&1 &

exec dbus-run-session icewm-session
