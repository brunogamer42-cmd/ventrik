# Pedido: definir permitir_lectura_a_los_paquetes en caja.cpp

Archivo: `src/common/antivirus/caja.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales (ni espacios, ni orden, ni las llaves de cierre de los `namespace`). Son dos cambios chicos y nada más.

## Por qué

Medido en Windows 10: si una carpeta (y lo que tiene adentro) hereda una ACE para un paquete de aplicación (un SID S-1-15-2-…, por ejemplo el de otra app instalada que se dio permiso en `AppData`), un proceso de integridad baja que no es AppContainer (la caja común de clamscan) no puede abrir esos archivos (error 5). Sumando lectura para "ALL APPLICATION PACKAGES" (S-1-15-2-1) los abre. La base de virus de Ventrik está en `%LOCALAPPDATA%\Ventrik\ClamAV\base` y en esta PC hereda una ACE así: todo análisis da "no se pudo analizar".

`src/common/antivirus/caja.h` ya declara (no lo cambies):

```cpp
bool permitir_lectura_a_los_paquetes(const std::wstring& carpeta);
```

## Cambio 1: la función nueva

Definila en `namespace ventrik::antivirus` **fuera** del `namespace {` anónimo, justo después de la función `bandera_de_solo_escritura(DWORD version_mayor)` (que ya está fuera del anónimo), dejando una línea en blanco antes y después:

```cpp
bool permitir_lectura_a_los_paquetes(const std::wstring& carpeta) {
  if (!es_windows_8_o_mas()) {
    return false;
  }
  const Manija h = abrir_carpeta(carpeta, static_cast<DWORD>(READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES));
  BYTE paquetes[] = {1, 2, 0, 0, 0, 0, 0, 15, 2, 0, 0, 0, 1, 0, 0, 0};
  return h && dar_permiso(h.get(), paquetes, kPermisoDeLectura);
}
```

`es_windows_8_o_mas`, `abrir_carpeta`, `dar_permiso`, `kPermisoDeLectura` y `Manija` ya existen en el archivo. `dar_permiso` no repite la ACE si ya está (usa `ya_tiene_permiso`), así que llamarla muchas veces no cambia nada. Antes de Windows 8 no existen los paquetes: devuelve `false` sin tocar nada.

## Cambio 2: que permitir_lectura la use

`permitir_lectura` hoy es:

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

Tiene que quedar así (la declaración de `caja.h`, que `caja.cpp` ya incluye, la hace visible acá):

```cpp
void permitir_lectura(const std::wstring& carpeta, std::vector<BYTE>& contenedor) {
  permitir_lectura_a_los_paquetes(carpeta);
  const Manija h = abrir_carpeta(carpeta, static_cast<DWORD>(READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES));
  if (h) {
    dar_permiso(h.get(), contenedor.data(), kPermisoDeLectura);
  }
}
```

## Qué no hacer

- No cambies `permitir_escritura`, `dar_permiso`, `ya_tiene_permiso`, `abrir_carpeta`, `correr_en_caja` ni ninguna otra función.
- No uses `WinBuiltinAnyPackageSid` ni `ConvertStringSidToSidW` (la versión clásica compila con el SDK 7.1A).
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Pruebas

`tests/prueba_caja_con_internet.cpp` (en el contexto): "permitir_lectura_a_los_paquetes deja leer una carpeta con un paquete ajeno*" (sin carpeta da `false`; con un paquete ajeno da `true` dos veces y queda una sola ACE para AC) y "despues de una caja con internet*" (lo de freshclam sigue andando).
