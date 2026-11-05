# Pedido: caja.cpp usa la estación propia y da lectura a "todos los paquetes"

Archivo: `src/common/antivirus/caja.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales (ni espacios, ni orden, ni las llaves de cierre de los `namespace`). Son tres cambios chicos y nada más.

## Cambio 1: sacar la clase vieja

Borrá entera la clase `EscritorioDeLaCaja` de `caja.cpp`: la declaración (`class EscritorioDeLaCaja { ... };`), el constructor `EscritorioDeLaCaja::EscritorioDeLaCaja() { ... }` y el destructor `EscritorioDeLaCaja::~EscritorioDeLaCaja() { ... }`. Están juntos, entre el final de `sid_del_contenedor()` y el principio de `entorno_de_la_caja(...)`. Dejá una línea en blanco entre `sid_del_contenedor()` y `entorno_de_la_caja(...)`.

La clase ahora está en `src/common/antivirus/escritorio_de_la_caja.h` (en el contexto; no lo cambies), en `namespace ventrik::antivirus`, con este constructor:

```cpp
EscritorioDeLaCaja(bool con_contenedores, bool con_integridad);
```

Agregá `#include "common/antivirus/escritorio_de_la_caja.h"` en el grupo de los `#include "common/..."`, antes de `#include "common/cifrado/inicio.h"`.

## Cambio 2: crearla con la versión de Windows

En `correr_en_caja`, la línea

```cpp
  EscritorioDeLaCaja escritorio;
```

pasa a ser

```cpp
  EscritorioDeLaCaja escritorio(es_windows_8_o_mas(), es_vista_o_mas());
```

(`es_windows_8_o_mas()` y `es_vista_o_mas()` ya existen arriba en el mismo archivo). No cambies nada más de `correr_en_caja`: `escritorio.listo()` y `escritorio.nombre()` se usan igual que antes.

## Cambio 3: lectura para "todos los paquetes" (S-1-15-2-1)

Desde Windows 8, cuando freshclam corre en el AppContainer (`con_internet`), `permitir_lectura` le pone a la carpeta del programa (la de ClamAV) una ACE heredable de lectura para el SID del contenedor `Ventrik.Caja`. Medido: después de eso, los procesos de integridad baja que no son AppContainer (la caja común de clamscan) ya no pueden cargar los archivos de esa carpeta (clamscan cae con 0xC0000135). Sumando también lectura para "ALL APPLICATION PACKAGES" (S-1-15-2-1) vuelve a andar.

`permitir_lectura` hoy es:

```cpp
void permitir_lectura(const std::wstring& carpeta, std::vector<BYTE>& contenedor) {
  const Manija h = abrir_carpeta(carpeta, static_cast<DWORD>(READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES));
  if (h) {
    dar_permiso(h.get(), contenedor.data(), kPermisoDeLectura);
  }
}
```

Tiene que quedar así:

```cpp
void permitir_lectura(const std::wstring& carpeta, std::vector<BYTE>& contenedor) {
  const Manija h = abrir_carpeta(carpeta, static_cast<DWORD>(READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES));
  BYTE paquetes[] = {1, 2, 0, 0, 0, 0, 0, 15, 2, 0, 0, 0, 1, 0, 0, 0};
  if (h) {
    dar_permiso(h.get(), paquetes, kPermisoDeLectura);
    dar_permiso(h.get(), contenedor.data(), kPermisoDeLectura);
  }
}
```

El arreglo de bytes es el SID S-1-15-2-1 (revisión 1, dos subautoridades, autoridad 15, subautoridades 2 y 1, en little-endian), igual que el `internet[]` (S-1-15-3-1) que ya está en `correr_en_caja`. No uses `WinBuiltinAnyPackageSid` ni `ConvertStringSidToSidW`: la versión clásica compila con el SDK 7.1A, que no tiene esa constante, y el arreglo no necesita liberar memoria.

## Qué no hacer

- No cambies `permitir_escritura`, `dar_permiso`, `ya_tiene_permiso`, `sid_del_contenedor` ni ninguna otra función.
- No agregues comentarios ni otro código. Sin `memcpy`, `strcpy`, `sprintf`, `new`, `delete`.
- No borres `#include <array>` ni otros `#include`: se siguen usando.

## Pruebas

- `tests/prueba_caja_con_internet.cpp` (en el contexto): después de una caja con internet sobre una carpeta con 7-Zip, una caja común que arranca ese 7-Zip termina bien (hoy falla desde Windows 8).
- `tests/prueba_escritorio_de_la_caja.cpp` (en el contexto): cuatro cajas a la vez corren fuera de `WinSta0` y la estación del proceso no cambia.
- Además, las de `tests/prueba_antivirus.cpp` que usan la caja tienen que seguir pasando.
