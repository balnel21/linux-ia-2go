# Configuration matérielle requise — Azatoth 0.1.5 mini

Ce document donne la configuration **minimale** et la configuration **recommandée** pour faire tourner **Azatoth 0.1.5 mini** (Void Linux + IceWM + `llama.cpp` + modèle `LFM3 1.7B Frontend Coder heretic Q4_K_M`), à partir de mesures réelles réalisées sur le système.

---

## Tableau récapitulatif

| Composant | Configuration minimale (fonctionne, IA lente) | Configuration recommandée (confortable) |
|---|---|---|
| **Processeur (CPU)** | x86_64 (64 bits), 2 cœurs avec **SSE4.2** (fallback `x64` générique inclus mais très lent) | x86_64, **4 cœurs** (ou plus) avec **AVX2** (Intel Core 4e gén.+ ou AMD Ryzen) |
| **Mémoire vive (RAM)** | **2 Go** (zram activé automatiquement à 75 % de la RAM) | **4 Go à 8 Go** (aucun échange disque/zram, marge confortable) |
| **Clé USB (mode live)** | **4 Go** (ISO de 1,7 Go + petite partition `AZATOTH_DATA`) | **8 Go à 16 Go** en USB 3.0 (lecture du modèle plus rapide + espace pour projets/discussions/cache KV) |
| **Disque (si installé)** | **8 Go** minimum exigés par l'installateur (~6,0 Go occupés : système ~2,45 Go + modèle 1,05 Go + `/swapfile` 2,5 Go) | **20 Go** sur SSD (marge pour applications, documents, discussions et mises à jour) |
| **Firmware** | BIOS hérité (Legacy/CSM) ou UEFI 64 bits (**Secure Boot compatible** via enregistrement unique de la clé MOK) | UEFI 64 bits (**Secure Boot activé** ou désactivé) ou BIOS |
| **Carte graphique (GPU)** | Aucune carte dédiée requise : rendu logiciel Xorg/Mesa OK (1024×768 min.) | Carte intégrée Intel/AMD ou rendu logiciel (1280×800 ou 1920×1080) |
| **Vitesse IA attendue** | **~5 à 6 tokens/s** en SSE4.2 (2 cœurs) → appli de ~800 tokens en **~2 min 30** *(~1,7 tok/s / ~8 min en x64 sans SSE4.2)* | **~15 à 25 tokens/s** en AVX2 (4 cœurs) → appli de ~800 tokens en **~35 à 55 s** |

---

## Mesures réelles et méthode

### 1. Vitesse du moteur IA (`llama-server`, LFM3 1.7B Q4_K_M, `-c 4096 --no-repack`)

Mesures effectuées sur la machine de construction (**CPU serveur Intel Xeon**, 8 vCPU, Linux x86_64) en forçant successivement les backends CPU inclus dans l'ISO (`AVX2`, `libggml-cpu-sse42.so` seul, puis `libggml-cpu-x64.so` seul) :

| Backend CPU | Threads | Lecture prompt (pp) | Génération (tg) | Temps estimé appli ~800 tokens | RSS pic `llama-server` |
|---|---:|---:|---:|---:|---:|
| **AVX2 (natif)** | 1 | 37,2 tok/s | 5,5 tok/s | ~2 min 26 s (146 s) | 1 228 Mo |
| **AVX2 (natif)** | 2 | 73,7 tok/s | 10,5 tok/s | ~1 min 16 s (76 s) | 1 228 Mo |
| **AVX2 (natif)** | 4 | 127,3 tok/s | 20,3 tok/s | **~39 s** | 1 229 Mo |
| **SSE4.2 seul** *(CPU ancien sans AVX2)* | 2 | 7,7 tok/s | 5,5 tok/s | ~2 min 26 s (146 s) | 1 227 Mo |
| **SSE4.2 seul** *(CPU ancien sans AVX2)* | 4 | 15,3 tok/s | 10,7 tok/s | ~1 min 15 s (75 s) | 1 227 Mo |
| **x64 générique** *(sans SSE4.2)* | 2 | 2,1 tok/s | 1,7 tok/s | ~7 min 49 s (469 s) | — |
| **x64 générique** *(sans SSE4.2)* | 4 | 4,1 tok/s | 3,4 tok/s | ~3 min 57 s (237 s) | — |

> **Note d'estimation sur des PC réels** *(le serveur de test est un Intel Xeon)* :
> - **PC portable/bureau AMD Ryzen (4+ cœurs AVX2, 8 Go RAM)** *(estimation)* : souvent comparable ou légèrement plus rapide que le test AVX2-4T (~18 à 25 tok/s, soit **~32 à 45 s** pour une appli de 800 tokens), selon la bande passante mémoire DDR4/DDR5.
> - **Vieux PC dual-core 2 Go RAM (ex. Intel Core 2 Duo / Pentium / Celeron / Core i3 1re–3e gén.)** *(estimation)* : ~3 à 6 tok/s en SSE4.2 (**~2 à 4 min** pour 800 tokens) et ~1 à 2 tok/s sur un très vieux processeur sans SSE4.2 (**~7 à 10 min**).

### 2. Mémoire vive (RAM) mesurée dans QEMU (2 Go RAM)

Testé dans une machine virtuelle QEMU limitée à **2 048 Mo de RAM** (1 970 Mo visibles par le noyau) avec zram actif (1 477 Mo compressés) :

- **Bureau IceWM + panneau IA WebKitGTK + `llama-server` prêt (modèle chargé en `mmap`)** : **481 Mo** utilisés, **1 489 Mo** disponibles, **0 Mo** de swap zram utilisé.
- **Après génération IA + recherche BM25 + appli enregistrée** : **484 Mo** utilisés, **1 485 Mo** disponibles, **0 Mo** de swap utilisé.
- Le modèle GGUF (1,05 Go) est mappé en cache de pages (`mmap`) : Linux libère automatiquement ces pages si une application ouverte (Lite XL, Traitement de texte ou appli HTML) demande de la RAM. **2 Go tiennent donc bien** en usage normal (bureau + IA + une appli ouverte).

### 3. Stockage et firmware

- **Taille de l'ISO** : **1,7 Go** (1 795 162 112 octets).
- **Installation sur disque** : `ia-installer` vérifie un minimum de **8 Go** (20 Go conseillés). L'installation complète occupe environ **6,0 Go** (rootfs ~2,45 Go + modèle 1,05 Go + fichier d'échange `/swapfile` de 2,5 Go pour la mise en veille prolongée).
- **Firmware & Secure Boot** : démarrage testé et validé en **BIOS** (Syslinux) et **UEFI** (GRUB 2.12). **Secure Boot pris en charge** via `shim` signé par Microsoft + enregistrement unique de la clé publique `ENROLL_THIS_KEY_IN_MOKMANAGER.cer` dans MokManager au premier démarrage (clé valable ensuite pour le mode live USB et le système installé). Le démarrage BIOS hérité et UEFI sans Secure Boot restent pleinement fonctionnels.
