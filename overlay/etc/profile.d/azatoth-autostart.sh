if [ "$(id -un)" = "ia" ] && [ -z "$DISPLAY" ] && [ "$(tty 2>/dev/null)" = "/dev/tty1" ]; then
  if grep -qw 'azatoth.install' /proc/cmdline; then
    exec sudo /usr/local/bin/azatoth-install-boot
  fi
  exec startx >/tmp/startx.log 2>&1
fi
