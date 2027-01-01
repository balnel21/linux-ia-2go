#!/bin/sh
# Assemble azatoth-0.1.5-mini.iso from its two parts and checks the SHA-256.
# Usage: sh assembler-azatoth-0.1.5-mini.sh   (Linux, macOS, or a terminal in the folder of the parts)
set -eu
cd "$(dirname "$0")"
P1="azatoth-0.1.5-mini.iso.001"
P2="azatoth-0.1.5-mini.iso.002"
ISO="azatoth-0.1.5-mini.iso"
EXPECTED="4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8"

for p in "$P1" "$P2"; do
  if [ ! -f "$p" ]; then
    echo "ERREUR : $p introuvable dans ce dossier." >&2
    exit 1
  fi
done

echo "Assemblage de $ISO..."
cat "$P1" "$P2" > "$ISO"

if command -v sha256sum >/dev/null 2>&1; then
  ACTUAL="$(sha256sum "$ISO" | cut -d' ' -f1)"
elif command -v shasum >/dev/null 2>&1; then
  ACTUAL="$(shasum -a 256 "$ISO" | cut -d' ' -f1)"
else
  echo "ERREUR : ni sha256sum ni shasum n'est disponible." >&2
  exit 1
fi

echo "Attendu : $EXPECTED"
echo "Obtenu  : $ACTUAL"
if [ "$ACTUAL" = "$EXPECTED" ]; then
  echo "OK : $ISO est reconstituee et intacte."
  exit 0
fi
echo "ERREUR : l'empreinte ne correspond pas. Retelecharge les deux parties." >&2
rm -f "$ISO"
exit 1
