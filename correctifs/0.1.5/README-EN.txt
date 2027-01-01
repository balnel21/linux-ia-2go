Azatoth 0.1.5 mini - Correctifs (patches)
=========================================

Contents
--------
  azatoth-0.1.5-correctif-00-mecanisme.tar.gz       Signed patch mechanism (install once by hand)
  azatoth-0.1.5-correctif-01-icones-icewm.tar.gz    IceWM title-bar button icons (red cross = close, maximize, minimize)
  azatoth-0.1.5-correctif-02-zram-swap.tar.gz       zram + 1 GB fallback swap file on AZATOTH_DATA
  *.tar.gz.sig                                      Detached signature of each archive (Azatoth key)
  SHA256SUMS                                        sha256 checksums of the archives
  azatoth-correctifs.pem                            Azatoth public certificate (PEM)
  ENROLL_THIS_KEY_IN_MOKMANAGER.cer                 Same public certificate (DER, the Secure Boot one)
  LISEZMOI.txt / README-EN.txt                      This file

Installation (system installed on disk)
---------------------------------------
1. Copy this "correctifs" folder to the AZATOTH_DATA partition.
2. Copy the three archives AND their .sig files into the folder mises-a-jour on AZATOTH_DATA
   (create it if needed): AZATOTH_DATA/mises-a-jour/
3. Boot Azatoth, open a terminal (xterm) and install patch 00 once:
       cd /mnt/persist/mises-a-jour
       tar -xzf azatoth-0.1.5-correctif-00-mecanisme.tar.gz
       sudo sh azatoth-0.1.5-correctif-00-mecanisme/apply.sh
   (password for user ia: live)
   Patch 00 installs the mechanism, then immediately applies patches 01 and 02 found in
   mises-a-jour/ after checking their signatures.
4. Reboot to see the new window button icons.

After that, at every boot, the mechanism checks and applies new patches in mises-a-jour/.
On an installed system each patch is applied only once (tracked in
/var/lib/azatoth/correctifs/appliques). Log: /var/log/azatoth-correctifs.log

Alternative: manual install of each patch
-----------------------------------------
       tar -xzf azatoth-0.1.5-correctif-01-icones-icewm.tar.gz
       sudo sh azatoth-0.1.5-correctif-01-icones-icewm/apply.sh
apply.sh scripts are safe to run again (idempotent).

Live mode (USB stick, not installed)
------------------------------------
In live mode Azatoth starts from the ISO every boot: anything installed into the system
(including the patch 00 mechanism) is lost at reboot. AZATOTH_DATA persistence only keeps
your projects. So in live mode, repeat step 3 at each boot, or apply each patch by hand.
The patches themselves stay on AZATOTH_DATA. Automatic boot-time patching in live mode will
be built into the next ISO.

Verify a signature by hand (optional)
-------------------------------------
       openssl x509 -in azatoth-correctifs.pem -pubkey -noout > /tmp/azatoth-pub.pem
       openssl dgst -sha256 -verify /tmp/azatoth-pub.pem \
           -signature azatoth-0.1.5-correctif-01-icones-icewm.tar.gz.sig \
           azatoth-0.1.5-correctif-01-icones-icewm.tar.gz
   Expected answer: Verified OK
       sha256sum -c SHA256SUMS

Patch details
-------------
00 - Mechanism: installs /usr/local/bin/azatoth-correctifs-boot and the public certificate in
     /usr/share/azatoth/correctifs/, hooked at the end of /etc/rc.local (run at boot by runit,
     after AZATOTH_DATA is mounted). Unsigned archives or archives whose signature does not
     match the Azatoth certificate are rejected.
01 - IceWM icons: adds close/maximize/restore/minimize (A = active window, I = inactive,
     O = hover) to /usr/share/icewm/themes/Azatoth/. The rightmost button (red cross) closes.
02 - zram + swap: keeps zram (75% of RAM, already enabled in 0.1.5); if AZATOTH_DATA is
     mounted as ext4 with enough free space (at least 2.5 GB free), a 1 GB fallback swap file
     /mnt/persist/azatoth-swapfile is created and enabled with a lower priority than zram.
     Log: /var/log/azatoth-swap.log
