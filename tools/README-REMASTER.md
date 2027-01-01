# Remastériser une ISO — `tools/remaster.sh`

Ce script fabrique une nouvelle ISO à partir d'une ISO existante (Azatoth mini ou Mini IA Code Debian),
sans tout reconstruire : pas de téléchargement ni de réinstallation de paquets. Pratique pour les
versions mineures et pour intégrer des correctifs dans l'ISO.

Le même script reconnaît tout seul les deux dispositions :

| Distro | Système compressé | Contenu |
|---|---|---|
| Azatoth (Void) | `/LiveOS/squashfs.img` | contient `LiveOS/rootfs.img` (image ext3 montée en loop) |
| Mini IA Code (Debian) | `/live/filesystem.squashfs` | la racine du système directement |

## Utilisation

```bash
tools/remaster.sh <input.iso> <output.iso> [options]
```

| Option | Effet |
|---|---|
| `--overlay DIR` | copie le dossier `DIR` (avec `cp -a`) à la racine du système live. Ex. `DIR/etc/mon-fichier` devient `/etc/mon-fichier`. |
| `--iso-overlay DIR` | copie `DIR` à la racine de l'ISO, hors squashfs (ex. remplacer un modèle dans `/models` ou `/modeles`, ou un menu de démarrage). |
| `--chroot-script FILE` | exécute ce script bash en chroot dans le système live (`/proc`, `/sys`, `/dev`, `/dev/pts` montés puis démontés). |
| `--label NOM` | change le nom de volume de l'ISO (32 caractères max). Sur Azatoth, `root=live:CDLABEL=...` est aussi mis à jour dans les menus isolinux et GRUB. |
| `--fast` | compresse en gzip au lieu de xz : plus rapide, ISO plus grosse. Pour les tests seulement. |
| `--workdir DIR` | dossier de travail (par défaut : à côté de l'ISO de sortie). |
| `--keep-work` | garde le dossier de travail. |

Le script se relance tout seul avec `sudo` si besoin (root est nécessaire pour les fichiers
périphériques, le montage et le chroot). Il vérifie les outils (`xorriso`, `squashfs-tools`,
`e2fsprogs`) et l'espace disque (environ 3 fois la taille de l'ISO + 3 Gio), et supprime son
dossier de travail à la fin, même en cas d'erreur. Il écrit `<output.iso>.sha256` à côté de l'ISO.

### Exemples

```bash
# Ajouter un fichier témoin (test rapide)
mkdir -p ov/etc && echo test > ov/etc/remaster-test
tools/remaster.sh azatoth-0.1.5-mini.iso azatoth-test.iso --overlay ov --fast

# Intégrer des correctifs dans l'ISO Debian (version finale en xz)
tools/remaster.sh mini-ia-code-0.1.5.iso mini-ia-code-0.1.6.iso --overlay mes-corrections --chroot-script ajustements.sh
```

## Ce que fait le script

1. Extrait l'ISO avec `xorriso` (osirrox).
2. Extrait le squashfs avec `unsquashfs` (en gardant propriétaires, droits, liens et périphériques) ; sur Azatoth, monte `rootfs.img`.
3. Copie l'overlay, puis lance le script chroot s'il y en a un.
4. Recompresse avec `mksquashfs`, même compression et même taille de bloc que l'original (xz), ou gzip avec `--fast`.
5. Met à jour les fichiers de contrôle présents : `sha256sum.txt` / `md5sum.txt` (recalculés depuis l'ISO produite), `filesystem.size`.
6. Réécrit l'ISO en repartant de l'ISO d'origine et en ne remplaçant que les fichiers modifiés, avec `-boot_image any replay` : le démarrage BIOS (isolinux), UEFI (image EFI El Torito) et hybride USB (MBR/GPT) est conservé à l'identique.
   (Remplacer toute l'arborescence ferait perdre le démarrage BIOS : c'est pour cela que seuls les fichiers modifiés sont remplacés.)

## Secure Boot

Tant qu'on ne change ni le noyau, ni l'initrd de démarrage, ni shim/GRUB, les signatures restent valables.
Le script compare ces fichiers avant/après et affiche un avertissement s'ils ont changé.

- **Azatoth** : un nouveau `boot/vmlinuz` doit être signé avec la clé MOK Azatoth :
  ```bash
  sbsign --key /workspace/azatoth-keys/azatoth-mok.key --cert /workspace/azatoth-keys/azatoth-mok.crt --output vmlinuz.signed vmlinuz
  sbverify --cert /workspace/azatoth-keys/azatoth-mok.crt vmlinuz.signed
  ```
  puis placé dans l'ISO avec `--iso-overlay`. Un nouveau GRUB EFI doit être reconstruit avec sa section SBAT puis signé de la même façon (voir `patch-mklive.py`).
  **Ne jamais mettre la clé privée dans l'ISO, le dépôt ou une archive.**
- **Mini IA Code (Debian)** : garder le shim, GRUB et le noyau signés par Debian. Si le noyau est mis à jour dans le système, copier aussi le nouveau noyau/initrd Debian signé dans `/live/` de l'ISO.

## Limites

- Le noyau et l'initrd utilisés au démarrage sont ceux de l'ISO (`/boot` pour Azatoth, `/live` pour Debian), pas ceux du squashfs : une mise à jour du noyau dans le système doit être reportée à la main sur l'ISO.
- `filesystem.packages` (Debian) n'est pas régénéré : si des paquets sont ajoutés ou retirés en chroot, cette liste devient approximative (sans effet sur le démarrage).
- Le script chroot n'a pas d'accès réseau particulier ; l'installation de paquets demande un accès réseau dans le chroot.
- Sur Azatoth, `rootfs.img` a environ 1 Gio de libre ; il est agrandi automatiquement si l'overlay ne rentre pas.
- Les ISO de test en `--fast` (gzip) sont plus grosses : ne pas les publier.

## Propriété des fichiers de l'overlay (correctif sudoers)

`remaster.sh` copie `--overlay` et `--iso-overlay` avec `cp -a --no-preserve=ownership` (en tant que `root`). Cela évite que des répertoires système comme `/etc/sudoers.d` héritent de l'UID de l'utilisateur qui a préparé l'overlay (ex. `uid 1000`), ce qui ferait échouer `sudo` dans le système live. Si certains fichiers dans `/home/<user>` doivent appartenir à un utilisateur non-root, appliquez `chown` dans le `--chroot-script`.
