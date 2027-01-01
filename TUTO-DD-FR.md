# Tuto : écrire l'ISO sur une clé USB en mode DD

Les ISO de Mini IA Code (Linux Azatoth 8 Go) et d'Azatoth mini (2 Go) sont **hybrides** : on peut les copier telles quelles sur une clé USB, octet par octet (c'est ce qu'on appelle le mode « DD »).

> ⚠️ **Tout le contenu de la clé sera effacé.** Vérifie bien que tu choisis la bonne clé : si tu te trompes de disque, tu peux effacer ton disque dur.

**Compatibilité** : PC x86-64 (Intel ou AMD) et Mac Intel. Les Mac Apple Silicon (M1 à M5) **ne démarreront pas** sur cette clé.

## 0. Avant de commencer
1. Télécharge l'ISO et son fichier `.sha256`.
2. Pour Azatoth mini en deux morceaux (`.iso.001` et `.iso.002`), reconstitue d'abord l'ISO avec l'assembleur fourni (`.bat` sous Windows, `.sh` sous Linux/Mac), ou télécharge l'ISO seule.
3. Vérifie l'empreinte :
   - Windows : `certutil -hashfile azatoth-0.1.5-mini.iso SHA256`
   - Linux : `sha256sum azatoth-0.1.5-mini.iso`
   - Mac : `shasum -a 256 azatoth-0.1.5-mini.iso`
   Le résultat doit être identique au contenu du fichier `.sha256`.
4. Clé USB : 8 Go minimum (16 Go conseillés) pour Mini IA Code, 4 Go minimum pour Azatoth mini. USB 3 fortement conseillé.

## 1. Sous Windows (Rufus)
1. Télécharge Rufus sur https://rufus.ie (version portable, pas besoin d'installer).
2. Branche la clé, lance Rufus et choisis la clé dans **Périphérique**.
3. Clique sur **SÉLECTION** et choisis l'ISO.
4. Laisse le reste par défaut et clique sur **DÉMARRER**.
5. Quand Rufus demande le mode d'écriture, choisis **« Écrire en mode Image DD »**, puis OK.
6. Attends la fin (barre verte « PRÊT »), puis éjecte la clé.

Autre outil possible : balenaEtcher (https://etcher.balena.io), qui écrit toujours en mode DD.

## 2. Sous Linux (commande dd)
1. Branche la clé et repère son nom :
   ```
   lsblk
   ```
   Repère la clé par sa taille (ex. `/dev/sdb`). **Prends le disque entier (`/dev/sdb`), pas une partition (`/dev/sdb1`).**
2. Démonte ses partitions si elles sont montées :
   ```
   sudo umount /dev/sdb?*
   ```
3. Écris l'ISO (remplace `/dev/sdX` par ta clé) :
   ```
   sudo dd if=azatoth-0.1.5-mini.iso of=/dev/sdX bs=4M status=progress oflag=sync
   ```
4. Attends le retour de l'invite de commande, puis :
   ```
   sync
   ```

## 3. Sous macOS (Mac Intel seulement pour démarrer)
1. Branche la clé et repère son numéro :
   ```
   diskutil list
   ```
   Repère la clé (ex. `/dev/disk4`, marquée « external, physical »).
2. Démonte-la :
   ```
   diskutil unmountDisk /dev/disk4
   ```
3. Écris l'ISO (utilise `rdisk`, c'est plus rapide ; remplace 4 par ton numéro) :
   ```
   sudo dd if=azatoth-0.1.5-mini.iso of=/dev/rdisk4 bs=4m
   ```
   Pour voir la progression, appuie sur `Ctrl+T`.
4. À la fin, si macOS dit « disque illisible », clique sur **Éjecter** (surtout pas « Initialiser »), puis :
   ```
   diskutil eject /dev/disk4
   ```

## 4. Démarrer sur la clé
- **PC** : au démarrage, appuie sur la touche du menu de démarrage (souvent F12, F11, F8, Échap ou F2 selon la marque) et choisis la clé USB (de préférence l'entrée « UEFI »).
- **Mac Intel** : éteins le Mac, rallume-le en maintenant la touche **Option (⌥)**, puis choisis « EFI Boot ». Sur les Mac avec puce T2 (2018-2020), il faut d'abord autoriser le démarrage externe dans l'Utilitaire Sécurité au démarrage (mode de récupération, Cmd+R).
- **Secure Boot (Azatoth mini)** : au premier démarrage, inscris la clé `ENROLL_THIS_KEY_IN_MOKMANAGER.cer` dans MokManager (voir le guide d'installation), ou désactive Secure Boot.

## 5. En cas de problème
- La clé n'apparaît pas au démarrage : réécris-la en mode DD, essaie un autre port USB ou l'entrée « UEFI » du menu.
- Pour réutiliser la clé sous Windows ensuite : reformate-la avec Rufus ou la Gestion des disques (supprime les partitions, puis crée un nouveau volume).
