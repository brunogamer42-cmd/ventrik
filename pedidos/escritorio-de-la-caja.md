# Pedido: estación de ventanas propia para la caja del antivirus

Archivo nuevo: `src/common/antivirus/escritorio_de_la_caja.h`. Es un encabezado solo (todo `inline`), C++17, que compila con Visual Studio 2022 (x64) y con Visual Studio 2017 v141_xp (Win32, Windows SDK 7.1A). Advertencias como errores (/W4 /WX). Devolvé el archivo entero.

## Para qué

La caja del antivirus arranca programas (clamscan, freshclam, 7-Zip) con un token restringido. Hoy los arranca en un escritorio propio dentro de la estación de ventanas del usuario (`WinSta0`). En Windows XP eso no anda: el token restringido no tiene acceso a `WinSta0` y todo programa termina con 0xC0000142. Medido en XP y en Windows 10: anda si el escritorio va dentro de una **estación de ventanas propia**, creada con `CreateWindowStationW` **sin nombre** (con nombre da error 5 si no se es administrador). Se hace igual en todas las versiones de Windows.

## Interfaz exacta

```cpp
#pragma once

#include <array>
#include <string>

#include <windows.h>
#include <sddl.h>

#include "common/antivirus/caja.h"

namespace ventrik::antivirus {

class EscritorioDeLaCaja {
 public:
  EscritorioDeLaCaja(bool con_contenedores, bool con_integridad);
  ~EscritorioDeLaCaja();
  EscritorioDeLaCaja(const EscritorioDeLaCaja&) = delete;
  EscritorioDeLaCaja& operator=(const EscritorioDeLaCaja&) = delete;
  bool listo() const { return escritorio_ != nullptr; }
  wchar_t* nombre() { return nombre_.empty() ? nullptr : &nombre_[0]; }

 private:
  HWINSTA estacion_ = nullptr;
  HDESK escritorio_ = nullptr;
  std::wstring nombre_;
};

}
```

El constructor y el destructor se definen fuera de la clase, en el mismo archivo, con `inline`. No agregues otros miembros públicos ni funciones libres.

De `common/antivirus/caja.h` (ya existe, no lo cambies) se usan:

```cpp
std::wstring nombre_al_azar(const std::wstring& prefijo);   // nombre al azar con ese prefijo; vacío si falla

class CandadoDeProcesos {   // RAII: toma el candado único con el que el programa crea procesos
 public:
  CandadoDeProcesos();
  ~CandadoDeProcesos();
};
```

## Qué hace el constructor (en este orden)

1. `const CandadoDeProcesos candado;` como primera línea: se mantiene tomado durante todo el constructor. Así ningún otro hilo crea procesos ni arma otra caja mientras la estación del proceso está cambiada (paso 7). No uses ningún otro mutex.
2. `const HWINSTA original = GetProcessWindowStation();` Si es `nullptr`, salir (queda sin listo).
3. Descriptor de la estación, con `ConvertStringSecurityDescriptorToSecurityDescriptorW(..., SDDL_REVISION_1, &descriptor, nullptr)`:
   `L"D:(A;;GA;;;WD)(A;;GA;;;SY)"` + (`con_contenedores` ? `L"(A;;GA;;;AC)"` : `L""`) + (`con_integridad` ? `L"S:(ML;;NW;;;LW)"` : `L""`).
   Si falla, salir.
4. `SECURITY_ATTRIBUTES` con `nLength = sizeof(...)`, ese descriptor y `bInheritHandle = FALSE`. `estacion_ = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS, &atributos);` y enseguida `LocalFree` del descriptor (siempre, haya andado o no). Si `estacion_` es `nullptr`, salir. Si `GetLastError()` dice `ERROR_ALREADY_EXISTS` **no es error**: sin nombre, Windows devuelve la misma estación a dos cajas que corren a la vez, y está bien compartirla (cada una tiene su escritorio con nombre al azar).
5. Nombre de la estación: `std::array<wchar_t, 256> estacion{};` y `GetUserObjectInformationW(estacion_, UOI_NAME, estacion.data(), static_cast<DWORD>(sizeof(estacion)), &necesarios)`; si devuelve 0, salir. Después `estacion.back() = L'\0';`.
6. `const std::wstring propio = nombre_al_azar(L"VentrikCaja");` Si está vacío, salir. Descriptor del escritorio (igual que hoy):
   `L"D:(A;;0x200c7;;;WD)(A;;GA;;;SY)"` + (`con_contenedores` ? `L"(A;;0x200c7;;;AC)"` : `L""`) + (`con_integridad` ? `L"S:(ML;;NW;;;LW)"` : `L""`). Si la conversión falla, salir.
7. `CreateDesktopW` crea el escritorio en la estación **del proceso**. Por eso: `SetProcessWindowStation(estacion_)`; si devuelve 0, `LocalFree` del descriptor y salir. Si anduvo: `SetLastError(ERROR_SUCCESS);` `escritorio_ = CreateDesktopW(propio.c_str(), nullptr, nullptr, 0, DESKTOP_CREATEWINDOW, &atributos_del_escritorio);` guardar `const bool ya_estaba = GetLastError() == ERROR_ALREADY_EXISTS;` y **siempre** volver: `const bool vuelta = SetProcessWindowStation(original) != 0;`. Después `LocalFree` del descriptor del escritorio.
8. Si `escritorio_ != nullptr` y (`ya_estaba` o `!vuelta`): `CloseDesktop(escritorio_)` y `escritorio_ = nullptr`.
9. Si `escritorio_ != nullptr`: `nombre_ = std::wstring(estacion.data()) + L"\\" + propio;` (queda `estacion\escritorio`, que es lo que va en `STARTUPINFO.lpDesktop`).

Cada "salir" deja `escritorio_` en `nullptr` y `nombre_` vacío; `estacion_` puede quedar abierta y la cierra el destructor. La estación del proceso nunca queda cambiada al salir del constructor (salvo que `SetProcessWindowStation(original)` falle, y entonces no hay escritorio).

## Destructor

Primero `CloseDesktop(escritorio_)` si no es `nullptr`; después `CloseWindowStation(estacion_)` si no es `nullptr`.

## Reglas

- Sin comentarios en el código. Sin `memcpy`, `strcpy`, `sprintf`, `new`, `delete`. Sin tabulaciones; sangría de 2 espacios como el resto del proyecto.
- Solo funciones de Windows que existen en XP (todas las de arriba existen). No uses `CWF_CREATE_ONLY` (en XP el segundo parámetro tiene que ser 0).
- `GetUserObjectInformationW` recibe `HANDLE`: `estacion_` se pasa tal cual.
- No incluyas más encabezados que los de la interfaz.

## Prueba

`tests/prueba_escritorio_de_la_caja.cpp` (en el contexto): crea dos `EscritorioDeLaCaja`, mira que el nombre sea `estacion\VentrikCaja...` con una estación que no es la del proceso, que la del proceso no cambie, y corre cuatro cajas a la vez. También `la caja corre en un escritorio propio*` de `tests/prueba_antivirus.cpp`. Mientras `caja.cpp` no use este archivo, lo que mira la estación de las cajas que corren (`varias cajas a la vez*` y `la caja corre en un escritorio propio*`) todavía falla: en esta corrida se pide solo `el escritorio de la caja va en una estacion*`.
