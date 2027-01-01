# Azatoth 0.1.5 mini — la version 2 Go de Mini IA Code

**Azatoth 0.1.5 mini** est une distribution Linux minimale et **100 % hors ligne**, pensée pour les PC avec **2 Go de RAM**. Son seul but : une IA locale qui écrit des applications web (HTML/CSS/JS) en français.

- **Base** : Void Linux glibc (x86_64), bureau IceWM, éditeur Lite XL, presse-papiers Parcellite.
- **IA** : moteur `llama.cpp` (`llama-server`, local uniquement) + modèle **LFM3 1.7B Frontend Coder heretic** (Q4_K_M, 1,05 Gio).
- **Fenêtre IA** fixe sur le tiers gauche de l'écran (elle ne peut pas être fermée), fenêtres de test et outils sur les deux tiers droits.
- **Démarrage** : clé USB live ou installation sur disque, BIOS et UEFI, **Secure Boot pris en charge** (shim signé Microsoft + clé MOK Azatoth).
- **ISO** : 1 804 861 440 octets (environ 1,7 Gio). SHA-256 : `4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8`

La version pour 8 Go de RAM (Debian, plusieurs modèles) est dans le dépôt [distro-linux-ia](https://github.com/balnel21/distro-linux-ia).

## Politique de la ligne 2 Go

**La 0.1.5 est la dernière version majeure de la ligne 2 Go.** Elle continue d'être maintenue par des **correctifs** signés (dossier [`correctifs/0.1.5/`](correctifs/0.1.5/)), sans nouvelle ISO majeure. Les sources de ce dépôt contiennent déjà les changements des trois correctifs 0.1.5, pour la prochaine ISO qui les intégrera.

## Télécharger l'ISO

Deux possibilités, le résultat est exactement la même ISO :

1. **MEGA, en un seul fichier** : [azatoth-0.1.5-mini.iso sur MEGA](https://mega.nz/#!K1IUFRzQ!VHP8SPGVIqLHt1VRIwelji5XhvWXQiT25ny2-icxPb8), dans le dossier **« Mini IA Code »**. Rien à recoller.
2. **GitHub, en 2 parties** : [release azatoth-0.1.5-mini](https://github.com/balnel21/linux-ia-2go/releases/tag/azatoth-0.1.5-mini). GitHub limite chaque fichier à 2 Go, l'ISO est donc découpée en :
   - `azatoth-0.1.5-mini.iso.001` (996 147 200 octets)
   - `azatoth-0.1.5-mini.iso.002` (808 714 240 octets)

   Télécharge les deux parties, `assembler-azatoth-0.1.5-mini.bat` (Windows) ou `assembler-azatoth-0.1.5-mini.sh` (Linux/macOS), et mets-les dans le même dossier.

### Recoller les parties

- **Windows** : double-clique sur `assembler-azatoth-0.1.5-mini.bat`. Il recolle les deux parties avec `copy /b`, calcule l'empreinte SHA-256 et affiche **OK** ou **ERREUR**.
- **Linux / macOS** : dans un terminal, dans le dossier des parties :
  ```bash
  sh assembler-azatoth-0.1.5-mini.sh
  ```
- **À la main** :
  - Windows : `copy /b azatoth-0.1.5-mini.iso.001 + azatoth-0.1.5-mini.iso.002 azatoth-0.1.5-mini.iso`
  - Linux : `cat azatoth-0.1.5-mini.iso.001 azatoth-0.1.5-mini.iso.002 > azatoth-0.1.5-mini.iso` puis `sha256sum azatoth-0.1.5-mini.iso`

L'empreinte obtenue doit être `4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8`.

Ensuite, écris l'ISO sur une clé USB (Rufus en mode DD, ou `dd` sous Linux). Voir le [guide d'installation (FR)](GUIDE-INSTALLATION-AZATOTH-FR.md) ou l'[install guide (EN)](INSTALL-GUIDE-AZATOTH-EN.md).

## Secure Boot : enregistrer la clé MOK (une seule fois)

Au tout premier démarrage avec Secure Boot activé, un écran bleu **MokManager** apparaît :

1. Sur « Verification failed: (0x1A) Security Violation », appuie sur **Entrée**.
2. Sur « Press any key to perform MOK management », appuie sur une touche dans les 10 secondes.
3. Choisis **Enroll key from disk**, puis le volume **`AZATOTH_EFI`**, puis **`ENROLL_THIS_KEY_IN_MOKMANAGER.cer`**.
4. Choisis **Continue**, puis **Yes**, puis **Reboot**.

C'est à faire une seule fois par PC. Le certificat public est à la racine de ce dépôt, sur l'ISO et dans la release. Empreinte SHA-256 : `6D:3E:A7:E6:E0:9F:7E:43:21:32:C5:E9:5A:FF:51:07:87:B5:5B:9A:EC:F7:5F:EE:E4:FD:12:27:53:F0:E5:38`.

## Correctifs de la 0.1.5

| Correctif | Rôle |
|---|---|
| 00 mécanisme | Installe le mécanisme de correctifs signés, appliqués au démarrage depuis `mises-a-jour/` sur `AZATOTH_DATA`. À installer une fois à la main. |
| 01 icônes IceWM | Ajoute les icônes des boutons de fenêtre (fermer, agrandir, restaurer, réduire). |
| 02 zram + swap | Garde le zram et ajoute un fichier d'échange de secours de 1 Go sur `AZATOTH_DATA` (ext4). |

Chaque archive `.tar.gz` a une signature `.sig`, vérifiée avec le certificat public `azatoth-correctifs.pem` (le même que le certificat Secure Boot). Les empreintes sont dans `SHA256SUMS`.

Installation résumée (détails dans [`correctifs/0.1.5/LISEZMOI.txt`](correctifs/0.1.5/LISEZMOI.txt)) :

1. Copie les trois archives **et** leurs `.sig` dans `AZATOTH_DATA/mises-a-jour/`.
2. Dans un terminal (mot de passe de `ia` : `live`) :
   ```sh
   cd /mnt/persist/mises-a-jour
   tar -xzf azatoth-0.1.5-correctif-00-mecanisme.tar.gz
   sudo sh azatoth-0.1.5-correctif-00-mecanisme/apply.sh
   ```
   Le correctif 00 applique ensuite 01 et 02 après avoir vérifié leur signature.
3. Redémarre.

En mode live, ce qui est installé dans le système disparaît au redémarrage : il faut relancer l'étape 2 à chaque démarrage, jusqu'à la prochaine ISO.

## Contenu du dépôt

| Chemin | Contenu |
|---|---|
| `build.sh` | Construction complète de l'ISO avec `void-mklive`. |
| `patch-mklive.py` | Modifications de `void-mklive` (modèle dans `/models`, chaîne Secure Boot). |
| `postsetup.sh` | Configuration du système, compilation de `azatoth-server`/`azatoth-view`, signature Secure Boot. |
| `overlay/` | Fichiers ajoutés au système (configuration IceWM, scripts, thème, fond d'écran). |
| `src/` | Sources C du serveur local et de la visionneuse. |
| `web/` | Interface web de l'IA (HTML/CSS/JS). |
| `tools/remaster.sh` | Fabrique une nouvelle ISO à partir d'une ISO existante (voir `tools/README-REMASTER.md`). |
| `tools/assembler-*` | Utilitaires pour recoller l'ISO découpée. |
| `correctifs/0.1.5/` | Correctifs signés, signatures, certificat public, sources des correctifs. |
| `NOTES.md` | Notes techniques. |
| `GUIDE-*`, `INSTALL-GUIDE-*`, `CONFIG-*`, `SYSTEM-*` | Guides d'installation et configuration requise, FR et EN. |

**Ne sont pas dans le dépôt** : l'ISO (en release, découpée), le modèle GGUF (trop gros pour Git) et la **clé privée** de signature Azatoth, qui n'est jamais publiée.

## Reconstruire l'ISO

La méthode complète, étape par étape, est dans le fichier texte [RECONSTRUIRE.txt](RECONSTRUIRE.txt) (aussi joint à la release).

Les scripts utilisent des chemins fixes : le dépôt doit être dans `/workspace/azatoth` (ou adapte les chemins dans `build.sh`, `postsetup.sh` et `patch-mklive.py`). Il faut une machine Linux avec `sudo`, `python3`, `xorriso`, `sbsigntool`, `grub-mkstandalone`, et les binaires shim de Debian (`/usr/lib/shim/`).

1. Récupère `void-mklive` et les outils xbps statiques :
   ```bash
   git clone https://github.com/void-linux/void-mklive /tmp/void-mklive
   ```
   Les outils xbps statiques sont attendus dans `/tmp/xbps-static/usr/bin` (voir le README de void-mklive).
2. Télécharge le modèle depuis Hugging Face, dépôt `minas2025/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-GGUF` :
   ```bash
   mkdir -p /tmp/azatoth-cache
   curl -L -o /tmp/azatoth-cache/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-Q4_K_M.gguf \
     https://huggingface.co/minas2025/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-GGUF/resolve/main/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-Q4_K_M.gguf
   ```
3. Place les binaires `llama.cpp` (Linux x64, avec `llama-server` et ses bibliothèques `libggml-cpu-*.so`) dans `/tmp/azatoth-cache/llama-bin/`. Utilise de préférence la même version de llama.cpp que celle de la 0.1.5.
4. Prépare les clés de signature dans `/workspace/azatoth-keys/` : `azatoth-mok.key` (privée), `azatoth-mok.crt`, `ENROLL_THIS_KEY_IN_MOKMANAGER.cer`. Sans la clé privée d'origine, une reconstruction sera signée par une autre clé, et les utilisateurs devront enregistrer le nouveau certificat.
5. Lance :
   ```bash
   /workspace/azatoth/build.sh
   ```
   L'ISO et son `.sha256` sont écrits dans `/workspace/livraison/azatoth-0.1.5-mini/`.

Une reconstruction complète retélécharge les paquets Void : le résultat peut différer octet par octet de l'ISO publiée, même si le contenu est le même.

## Remastériser une ISO

Pour une petite modification ou pour intégrer des correctifs sans tout reconstruire :

```bash
tools/remaster.sh azatoth-0.1.5-mini.iso azatoth-nouvelle.iso --overlay mes-modifications
```

Le script garde le démarrage BIOS/UEFI/hybride et les signatures Secure Boot tant que le noyau, shim et GRUB ne changent pas. Détails : [`tools/README-REMASTER.md`](tools/README-REMASTER.md).

---

## English

**Azatoth 0.1.5 mini** is a minimal, fully offline Linux distribution (Void Linux + IceWM + Lite XL + `llama.cpp` + LFM3 1.7B Frontend Coder heretic Q4_K_M) for PCs with **2 GB of RAM**. The AI writes web apps (HTML/CSS/JS) from French prompts. It boots from USB or can be installed to disk, on BIOS and UEFI, with **Secure Boot** support (Microsoft-signed shim + Azatoth MOK key).

**Policy:** 0.1.5 is the last major version of the 2 GB line; it is maintained through signed correctifs (patches) in [`correctifs/0.1.5/`](correctifs/0.1.5/) (English instructions: `README-EN.txt`).

**Download the ISO** (same file either way):
- **MEGA, single file**: [MEGA link](https://mega.nz/#!K1IUFRzQ!VHP8SPGVIqLHt1VRIwelji5XhvWXQiT25ny2-icxPb8), folder "Mini IA Code".
- **GitHub, 2 parts**: [release azatoth-0.1.5-mini](https://github.com/balnel21/linux-ia-2go/releases/tag/azatoth-0.1.5-mini). Download `azatoth-0.1.5-mini.iso.001`, `azatoth-0.1.5-mini.iso.002` and the assembler for your system, into the same folder.
  - Windows: double-click `assembler-azatoth-0.1.5-mini.bat`.
  - Linux/macOS: `sh assembler-azatoth-0.1.5-mini.sh`
  - By hand: `cat azatoth-0.1.5-mini.iso.001 azatoth-0.1.5-mini.iso.002 > azatoth-0.1.5-mini.iso` (Windows: `copy /b ...001 + ...002 ...iso`).

  Expected SHA-256: `4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8`.

**Secure Boot:** on the first boot with Secure Boot enabled, MokManager appears. Press Enter, then any key, choose **Enroll key from disk**, select `AZATOTH_EFI` then `ENROLL_THIS_KEY_IN_MOKMANAGER.cer`, then **Continue**, **Yes**, **Reboot**. Only once per PC.

Full step-by-step method (French): [RECONSTRUIRE.txt](RECONSTRUIRE.txt). **Rebuild:** clone into `/workspace/azatoth`, get `void-mklive`, download `LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-Q4_K_M.gguf` from Hugging Face (`minas2025/LFM3-1.7B-OPUS55-FRONTEND-CODER-heretic-GGUF`) into `/tmp/azatoth-cache/`, put the llama.cpp binaries in `/tmp/azatoth-cache/llama-bin/`, put the signing keys in `/workspace/azatoth-keys/`, then run `build.sh`. For small changes, use `tools/remaster.sh` on the existing ISO.

The private signing key is never published.
