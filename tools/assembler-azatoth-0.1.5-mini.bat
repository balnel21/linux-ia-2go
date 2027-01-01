@echo off
chcp 65001 >nul
setlocal EnableExtensions
cd /d "%~dp0"
set "P1=azatoth-0.1.5-mini.iso.001"
set "P2=azatoth-0.1.5-mini.iso.002"
set "ISO=azatoth-0.1.5-mini.iso"
set "EXPECTED=4b376406194e13f6c3e52f6d1bc15616c24eacdbc14b7e9c4e8cb22b95933be8"

echo Assemblage de %ISO% a partir de %P1% et %P2%...
if not exist "%P1%" (
  echo ERREUR : %P1% introuvable dans ce dossier.
  goto :fin_erreur
)
if not exist "%P2%" (
  echo ERREUR : %P2% introuvable dans ce dossier.
  goto :fin_erreur
)

copy /b "%P1%" + "%P2%" "%ISO%" >nul
if errorlevel 1 (
  echo ERREUR : la copie a echoue ^(espace disque insuffisant ?^).
  goto :fin_erreur
)
if not exist "%ISO%" (
  echo ERREUR : %ISO% n'a pas ete cree.
  goto :fin_erreur
)

echo Verification SHA-256 de %ISO%...
set "ACTUAL="
for /f "skip=1 tokens=*" %%A in ('certutil -hashfile "%ISO%" SHA256') do (
  if not defined ACTUAL set "ACTUAL=%%A"
)
set "ACTUAL=%ACTUAL: =%"
echo Attendu : %EXPECTED%
echo Obtenu  : %ACTUAL%
if /i "%ACTUAL%"=="%EXPECTED%" (
  echo OK : %ISO% est reconstituee et intacte. Tu peux l'ecrire sur ta cle USB.
  pause
  exit /b 0
)
echo ERREUR : l'empreinte ne correspond pas. Retelecharge les deux parties.
del /f /q "%ISO%" >nul 2>&1
pause
exit /b 1

:fin_erreur
pause
exit /b 1
