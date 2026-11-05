@echo off
rem Ventrik: mide la caja del antivirus en esta PC (pensado para Windows XP).
rem Copiar la carpeta build\diagnostico_xp entera y hacer doble clic en este archivo.
rem El resultado queda en diagnostico.txt, al lado de este archivo.
cd /d "%~dp0"
echo Antes, cerrar Ventrik si esta abierto (tambien desde la bandeja).
echo.
echo Midiendo la caja en esta PC, puede tardar unos minutos...
echo.
set VENTRIK_DIAGNOSTICO=1
.\ventrik_pruebas.exe -tc="Diagnostico*" -s > diagnostico.txt 2>&1
.\ventrik_pruebas.exe -tc="la caja corre en un escritorio propio*" -s >> diagnostico.txt 2>&1
.\ventrik_pruebas.exe -tc="la caja elige la bandera*" -s >> diagnostico.txt 2>&1
.\ventrik_pruebas.exe -tc="Un pase vencido*" -s >> diagnostico.txt 2>&1
type diagnostico.txt
echo.
echo Listo. Mandar el archivo diagnostico.txt (esta al lado de este archivo).
echo.
pause
