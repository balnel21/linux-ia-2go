# Guide d'installation — Azatoth 0.1.5 mini

**Azatoth 0.1.5 mini** est un système Linux minimaliste (Void Linux + IceWM) avec une IA de programmation web en français (**LFM3 1.7B Frontend Coder heretic**, moteur `llama.cpp`), fonctionnant **100 % hors ligne** et conçu pour tourner sur un PC équipé de **2 Go de RAM** (avec zram).

## Ce qu'il te faut

> Voir aussi la [Configuration matérielle requise (FR)](CONFIG-REQUISE-AZATOTH-FR.md) détaillée avec les vitesses IA mesurées.

- Un PC **64 bits (x86_64)** avec au moins **2 Go de RAM** (BIOS ou UEFI).
- Une clé USB d'au moins **4 Go** (8 Go ou 16 Go conseillé avec persistance). **Tout le contenu de la clé sera effacé.**
- Environ **2 Go** d'espace disque pour télécharger l'ISO.

## 1. Télécharger et vérifier l'ISO

Deux possibilités, le résultat est exactement la même ISO :

- **MEGA, en un seul fichier** : [azatoth-0.1.5-mini.iso sur MEGA](https://mega.nz/#!K1IUFRzQ!VHP8SPGVIqLHt1VRIwelji5XhvWXQiT25ny2-icxPb8), dans le dossier **« Mini IA Code »**. Rien à recoller.
- **GitHub, en 2 parties** : [release azatoth-0.1.5-mini](https://github.com/balnel21/linux-ia-2go/releases/tag/azatoth-0.1.5-mini). Télécharge dans le même dossier :
  - `azatoth-0.1.5-mini.iso.001` et `azatoth-0.1.5-mini.iso.002`
  - `assembler-azatoth-0.1.5-mini.bat` (Windows) ou `assembler-azatoth-0.1.5-mini.sh` (Linux / macOS)
  - `azatoth-0.1.5-mini.iso.sha256`

### Recoller les parties (téléchargement GitHub)

- **Sous Windows** : double-clique sur `assembler-azatoth-0.1.5-mini.bat`. Il recolle les deux parties, vérifie l'empreinte SHA-256 et affiche **OK** ou **ERREUR**.
- **Sous Linux / macOS** : dans un terminal, dans le dossier des parties :
  ```bash
  sh assembler-azatoth-0.1.5-mini.sh
  ```

Tu obtiens `azatoth-0.1.5-mini.iso` (1 804 861 440 octets).

### Vérifier l'ISO (facultatif si l'utilitaire a affiché OK)

- **Sous Windows** : `certutil -hashfile azatoth-0.1.5-mini.iso SHA256`
- **Sous Linux / macOS** :
  ```bash
  sha256sum -c azatoth-0.1.5-mini.iso.sha256
  ```

L'empreinte attendue est `4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8`.

## 2. Écrire l'ISO sur une clé USB avec Rufus

### Option A : Mode simple (sans persistance)

1. Télécharge **Rufus** sur https://rufus.ie et lance-le.
2. Choisis ta clé USB dans **Périphérique**.
3. Clique sur **SÉLECTION** et choisis `azatoth-0.1.5-mini.iso`.
4. Clique sur **DÉMARRER** et choisis **Écrire en mode image DD** (ou ISO).
5. Attends la fin. En mode simple, tes projets sont effacés à l'arrêt du PC.

### Option B : Avec persistance USB (label `AZATOTH_DATA`)

Pour conserver tes applications, documents, corbeille et choix de clavier après redémarrage depuis la clé USB :

1. Écris d'abord `azatoth-0.1.5-mini.iso` sur la clé USB avec Rufus (en mode DD).
2. Dans l'espace non alloué restant sur la clé USB (via *Gestion des disques* sous Windows ou *GParted* sous Linux), crée une nouvelle partition **FAT32** ou **ext4** portant le nom de volume (label) exact : **`AZATOTH_DATA`**.
   - *Alternative sans partitionnement (en mode ISO)* : crée un fichier image ext4 nommé `azatoth-persist.img` à la racine de la clé USB.
3. Au démarrage, Azatoth détecte automatiquement `AZATOTH_DATA` (ou `azatoth-persist.img`) et y enregistre tout le dossier `Projets` (applications, `Documents`, `Corbeille`, clavier).

## 3. Démarrer sur la clé USB

1. Redémarre le PC et ouvre le menu de démarrage (souvent **F12**, **F8**, **F11**, **Échap** ou **F2** selon le constructeur).
2. Sélectionne ta clé USB (compatible **BIOS** et **UEFI**, **avec ou sans Secure Boot** — voir section 3 bis ci-dessous).
3. Au menu de démarrage :
   - **Azatoth 0.1.5 mini** : démarre directement sur le bureau IceWM avec l'IA prête sur le tiers gauche de l'écran.
   - **Installer Azatoth 0.1.5 mini sur ce PC** : lance directement l'installateur sur disque.

## 3 bis. Démarrer avec Secure Boot activé (une seule fois)

Azatoth 0.1.5 mini inclut un chargeur **shim signé par Microsoft** et une **clé de signature MOK Azatoth** (`ENROLL_THIS_KEY_IN_MOKMANAGER.cer`) qui signe GRUB et le noyau Linux. **Tu n'as plus besoin de désactiver Secure Boot dans le BIOS/UEFI.**

Au **tout premier démarrage** avec Secure Boot activé, un écran bleu (**MokManager**) apparaît une seule fois pour enregistrer la clé Azatoth dans la mémoire UEFI du PC :

1. Sur l'écran bleu **« Verification failed: (0x1A) Security Violation »**, appuie sur **Entrée** (*OK*).
2. Sur **« Press any key to perform MOK management »**, appuie sur une touche dans les 10 secondes.
3. Choisis **Enroll key from disk** puis appuie sur **Entrée**.
4. Sélectionne le volume **`AZATOTH_EFI`**, puis le fichier **`ENROLL_THIS_KEY_IN_MOKMANAGER.cer`**.
5. Choisis **Continue**, puis **Yes** pour confirmer l'enregistrement (sujet : `CN=Azatoth Secure Boot MOK`, empreinte SHA-1 affichée : `E6 DB B3 C3 EE A8 A9 10 5F B6 79 2A A2 03 99 39 75 68 69 30`).
6. Choisis **Reboot** : le PC redémarre et lance directement Azatoth 0.1.5 mini avec **Secure Boot toujours activé**.

Cette étape n'est à faire **qu'une seule fois par PC** : elle reste mémorisée pour la clé USB comme pour le système installé sur disque, et Windows démarre normalement.

## 4. Installer Azatoth sur le disque dur (deux modes)

Tu peux lancer l'installateur depuis le menu de démarrage ou en double-cliquant sur **« Installer sur le disque »** sur le Bureau. Deux modes sont proposés :

1. **Installer à côté de Windows (double démarrage)** :
   - Réduit automatiquement la partition Windows (NTFS) pour faire de la place à Azatoth (minimum 8 Go, conseillé 20 Go).
   - Installe GRUB avec une entrée **Azatoth 0.1.5 mini** et une entrée **Windows**.
   - *Important* : avant d'installer à côté de Windows, fais une sauvegarde et arrête Windows complètement (désactive le *Démarrage rapide* et BitLocker). Au premier redémarrage sur Windows, Windows peut lancer un contrôle de disque (`chkdsk`) : c'est normal, tes fichiers sont intacts.
2. **Utiliser tout le disque** :
   - Efface tout le disque cible et installe Azatoth seul (compatible BIOS et UEFI).

Identifiant par défaut après installation : utilisateur `ia`, mot de passe `live` (connexion automatique sur le bureau).

## 5. Utilisation quotidienne

- **Panneau IA (tiers gauche fixe)** : décris une application web en français, clique sur **Tester** pour l'ouvrir dans une fenêtre à droite, **Enregistrer** (ou `Ctrl+S`) pour créer son icône sur le Bureau, ou **Copier** vers **Lite XL**. Le code HTML/JS est vérifié automatiquement (syntaxe + exécution) avec une correction automatique en cas d'erreur.
- **Clavier** : boutons **FR / US / ES** en haut du panneau IA ou raccourci **Alt+Maj** (mémorisé).
- **Traitement de texte** : boutons **Nouveau**, **Ouvrir**, **Enregistrer** (`Ctrl+S`), **Transformer en application**, **Copier**, **Coller**, **Fermer**.
- **Dossiers du Bureau** : `Applications`, `Documents`, `Corbeille`.
- **Alimentation et mise en veille prolongée** :
  - Accessible depuis le menu Démarrer ou l'icône **Alimentation** de la barre des tâches : **Éteindre**, **Redémarrer** (avec confirmation) et **Mise en veille prolongée**.
  - En **mode live USB**, la mise en veille prolongée est désactivée (*« Disponible après installation »*).
  - Sur **système installé**, l'installateur crée automatiquement un fichier d'échange (`/swapfile`) de **2,5 Go** et configure `dracut` (`resume`) + GRUB (`resume=` / `resume_offset=`) pour `zzz -Z`.

## Limites connues

- Testé uniquement en machine virtuelle (QEMU, 2 Go RAM, BIOS et UEFI avec Secure Boot activé), pas encore testé sur matériel réel.
- La reprise après mise en veille prolongée (`zzz -Z`) sur système installé est configurée automatiquement par l'installateur, mais n'a pas encore été testée de bout en bout dans QEMU.
- Après une installation à côté de Windows, Windows peut lancer `chkdsk` au premier démarrage.


## Nouveautés d'Azatoth 0.1.5 mini

- **Historique des discussions** : chaque discussion est enregistrée automatiquement dans `/home/ia/Projets/.discussions/` (persistant sur clé USB `AZATOTH_DATA` ou disque installé). Tiroir **Discussions** dans la fenêtre IA : Nouvelle, Ouvrir, Renommer, Archiver, Supprimer (vers la Corbeille).
- **Mémoire de contexte** : bouton **+ Ajouter à la mémoire** sur chaque message et panneau **Mémoire** (`/home/ia/Projets/.memoire.txt`, plafonné à ~300 jetons). Mémoire de contexte uniquement (pas de réentraînement).
- **Recherche locale BM25 & Bibliothèque de code** : retrouve en moins d'1 ms les 1 à 2 extraits utiles des anciennes discussions ou applis enregistrées (ex. *« refais une appli comme Compteur »*) sans surcoût de latence.
- **Cache KV de préfixe & résumés en arrière-plan** : réutilisation du cache KV (`cache_prompt` + `--slot-save-path`) et résumés automatiques des discussions archivées quand l'IA est inactive (annulés dès que tu tapes).


## Correctifs

La 0.1.5 est la dernière version majeure de la ligne 2 Go ; elle est maintenue par des correctifs signés. Voir [`correctifs/0.1.5/LISEZMOI.txt`](correctifs/0.1.5/LISEZMOI.txt) et le [README](README.md#correctifs-de-la-015).
