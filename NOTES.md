# Azatoth 0.1.5 mini — Notes techniques

## Architecture
- **Base** : Void Linux glibc (`x86_64`), construit avec `void-mklive` (`mklive.sh` + `patch-mklive.py`), noyau `linux-lts`, ISO hybride BIOS (Syslinux) + UEFI (GRUB 2.12).
- **Allègement** : `base-minimal`, aucun stack Wi-Fi/Bluetooth/son/impression, pas de Python 3, pas de docs/man/headers, locales limitées à `fr_FR.UTF-8`, `en_US.UTF-8`, `es_ES.UTF-8`.
- **zram** : activé dans `/etc/rc.local` à 75 % de la RAM (~1,4 Go sur 2 Go) avec compression `zstd` (fallback `lz4`), priorité 100.
- **Bureau** : Xorg minimal + IceWM (thème personnalisé `Azatoth` sombre ardoise, polices `DejaVu Sans`, fond d'écran `/usr/share/azatoth/wallpaper.png`, moniteur CPU/RAM et bouton Alimentation dans la barre des tâches) + **PCManFM en mode bureau** (`pcmanfm --desktop`).
- **Moteur IA** : `llama-server` (backends CPU dynamiques AVX2 + fallback SSE4.2/x64), local uniquement (`127.0.0.1:8080`), `-c 4096 --no-repack --reasoning-format none`.
- **Modèle** : `LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-Q4_K_M.gguf` (1,05 Gio), 100 % hors ligne, placé dans `/models/` sur l'ISO (`/run/initramfs/live/models/`) et copié dans `/opt/azatoth/models/` lors de l'installation sur disque.
- **Serveur et visionneuse (sans Python, sans Firefox)** :
  - `azatoth-server` (C pur) sur `127.0.0.1:8765` : sert l'UI française (`index.html`, `writer.html`, `about.html`, `power.html`), relaie `/api/chat` en SSE vers `llama-server`, gère `/api/save`, `/api/test`, `/api/clipboard` (GET/POST via `xclip`), `/api/keyboard` (`setxkbmap`), `/api/documents`, `/api/power`.
  - `azatoth-view` (C + GTK+3 + WebKit2GTK 4.1) : panneau IA fixe sur le tiers gauche (`--no-close --dock-left`, règles IceWM `winoptions`) et fenêtres fermables (`window.close()` relié au signal `close`) sur les 2/3 droits.
- **Vérification automatique HTML/JS** : `app.js` vérifie la complétude HTML, l'absence de CSS/JS externes, la syntaxe JS (`new Function()`) et les erreurs d'exécution au chargement dans une `<iframe>` cachée (`sandbox="allow-scripts"`). En cas d'erreur, renvoie automatiquement une demande de correction au modèle (1 tentative) et affiche la version corrigée.
- **Outils** : Lite XL (`/home/ia/Projets`), Traitement de texte (`writer.html` : Nouveau, Ouvrir, Enregistrer, Transformer en application, Copier, Coller, Fermer), dossiers `Documents`, `Applications`, `Corbeille`, Parcellite, fenêtre « À propos » (`about.html` et bouton `?`).
- **Alimentation et mise en veille prolongée** :
  - Menu Démarrer et bouton barre des tâches : **Éteindre**, **Redémarrer** (avec confirmation) et **Mise en veille prolongée** (grisée en mode live avec infobulle « Disponible après installation »).
  - Règles `sudoers.d/azatoth-installer` sans mot de passe pour `poweroff`, `reboot`, `zzz`.
  - Sur système **installé**, `ia-installer` crée un `/swapfile` de 2,5 Go, l'ajoute à `/etc/fstab`, inclut le module dracut `resume` (`/etc/dracut.conf.d/10-resume.conf`) et configure `resume=UUID=... resume_offset=...` dans GRUB pour `zzz -Z`.

## Persistance USB
Au démarrage (`/etc/rc.local`), le système cherche automatiquement :
1. Une partition (ext4 ou FAT32) portant le label **`AZATOTH_DATA`**, ou
2. Un fichier image **`azatoth-persist.img`** à la racine du support live (`/run/initramfs/live/`).

S'il est trouvé, il est monté dans `/mnt/persist`, `/mnt/persist/Projets` est monté en `--bind` sur `/home/ia/Projets` (applications HTML, documents, corbeille, réglage clavier), et les icônes `.desktop` sont régénérées sur `/home/ia/Bureau`.

## Reconstruction
```bash
/workspace/azatoth/build.sh
```
Produit `/workspace/livraison/azatoth-0.1.5-mini/azatoth-0.1.5-mini.iso` et son `.sha256`.

## Secure Boot (UEFI)
- **Chaîne de confiance** : `shimx64.efi.signed` (Debian 16.1, signé Microsoft UEFI CA 2011 + 2023) → `grubx64.efi` (GRUB 2.12 autonome avec section `.sbat` niveau `grub,7` et modules intégrés, signé par la clé MOK Azatoth) → `vmlinuz` (noyau Void `linux-lts` signé par la clé MOK Azatoth).
- **Clés MOK** : stockées hors du dépôt Git dans `/workspace/azatoth-keys/` (`azatoth-mok.key` privée en 0600, `azatoth-mok.crt`, `ENROLL_THIS_KEY_IN_MOKMANAGER.cer`). Seul le certificat public `ENROLL_THIS_KEY_IN_MOKMANAGER.cer` est inclus dans le dépôt, l'ISO et la partition EFI.
- **Premier démarrage Secure Boot** : `shim` lance `mmx64.efi` (MokManager, signé Debian). L'utilisateur sélectionne *Enroll key from disk* → `ENROLL_THIS_KEY_IN_MOKMANAGER.cer` → *Continue* → *Yes* → *Reboot*. Une fois enregistrée en NVRAM, la clé est valable pour la clé USB et pour l'installation sur disque.
- **Modules noyau** : le noyau Void `linux-lts` n'active pas `CONFIG_MODULE_SIG_FORCE` ni le lockdown forcé en Secure Boot ; les modules noyau se chargent normalement sans re-signature individuelle.
- **Système installé** : `ia-installer` déploie `shimx64.efi`, `mmx64.efi`, `grubx64.efi` autonome signé et `ENROLL_THIS_KEY_IN_MOKMANAGER.cer` dans `/boot/efi/EFI/azatoth/` (et `/boot/efi/EFI/BOOT/` en mode complet), et enregistre l'entrée NVRAM `Azatoth` via `efibootmgr`. Le système étant 100 % hors ligne, le noyau signé n'est pas remplacé.

## Correctifs de la 0.1.5 (01/01/2027)
Publiés sans reconstruire l'ISO dans `/workspace/azatoth/correctifs/` (et sur MEGA dans `Mini IA Code/correctifs/`, dossier X1Z1nJSS qui contient `azatoth-0.1.5-mini.iso`).
Chaque correctif est une archive `.tar.gz` avec `apply.sh` (sh POSIX, root, idempotent), une signature détachée `.sig` (openssl dgst -sha256, clé MOK Azatoth) vérifiable avec le certificat public `azatoth-correctifs.pem`.

- **00 mécanisme** : `/usr/local/bin/azatoth-correctifs-boot`, appelé en fin de `/etc/rc.local`. Lit `mises-a-jour/*.tar.gz` + `.sig` sur AZATOTH_DATA (`/mnt/persist/mises-a-jour`) et sur le support live, vérifie la signature, refuse les chemins absolus ou `..`, applique dans l'ordre des noms. Live : réapplique à chaque démarrage. Installé : une seule fois (`/var/lib/azatoth/correctifs/appliques`). Journal `/var/log/azatoth-correctifs.log`. À installer une fois à la main sur la 0.1.5.
- **01 icônes IceWM** : `close/maximize/restore/minimize` × `A/I/O` (XPM 20x40, 2 images : normale + pressée) dans le thème Azatoth, plus `RolloverButtonsSupported=1`.
- **02 zram + swap** : `/usr/local/bin/azatoth-swap`, appelé en fin de `/etc/rc.local`. Garde le zram existant (75 % de la RAM) et, si AZATOTH_DATA est en ext2/3/4 avec au moins 2,5 Go libres, crée `/mnt/persist/azatoth-swapfile` (1 Go, priorité 10). Journal `/var/log/azatoth-swap.log`.
- **Limite live** : en mode live la racine est un overlay tmpfs remis à zéro à chaque démarrage, donc le mécanisme installé par le correctif 00 ne survit pas au redémarrage ; il faut le relancer à chaque session live jusqu'à la prochaine ISO, qui intégrera ces correctifs (déjà reportés dans `overlay/`).
- Sources des correctifs : `correctifs/sources/`. Rien n'a été poussé sur GitHub.

## Remastérisation d'ISO (01/01/2027)
- `tools/remaster.sh` (+ `tools/README-REMASTER.md`) : fabrique une nouvelle ISO à partir d'une ISO existante (overlay, script chroot, overlay ISO, changement de nom de volume), sans reconstruction complète. Même script que pour Mini IA Code Debian (`/workspace/mini-distro-ia/tools/`).
- Azatoth : `/LiveOS/squashfs.img` contient `LiveOS/rootfs.img` (ext3) ; le script le monte, applique les modifications, recompresse (xz, ou gzip avec `--fast`) et réécrit l'ISO en ne remplaçant que les fichiers modifiés (`-boot_image any replay`).
- Testé sur la 0.1.5 avec un fichier témoin `/etc/remaster-test` (`--fast`) : démarrage BIOS, UEFI (OVMF) et Secure Boot (OVMF secboot, clé MOK enregistrée) OK, témoin présent. `--label`, `--chroot-script` et `--iso-overlay` vérifiés.
- Durées mesurées : Azatoth ~25 s en `--fast`, ~45 s en xz ; Debian ~95 s en `--fast`, ~111 s en xz.
- Si le noyau ou GRUB change, le re-signer avec la clé MOK Azatoth (voir le README).
