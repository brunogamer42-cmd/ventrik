# Pedido: declarar las bajadas recordadas en guardados.h

Archivo: `src/client/guardados.h` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Solo se agregan declaraciones; las funciones se definen en otra corrida, en `guardados.cpp`.

## Por qué

Ventrik se olvida de los archivos que bajó cuando se cierra o se reconecta. Desde ahora `programa.dat` recuerda cada archivo bajado: en qué servidor, su número en el servidor, su tamaño, su huella SHA-256 y dónde quedó en la PC. Con eso, al volver a entrar, se comprueba la huella del archivo de la carpeta antes de mostrarlo como descargado.

## Cambio 1: constantes

- `kMaximoArchivoGuardados` pasa de `262144` a `655360`.
- Justo después de `constexpr std::size_t kMaximoBajadasAMedias = 32;` agregá:

```cpp
constexpr std::size_t kMaximoBajadasRecordadas = 256;
```

## Cambio 2: la estructura

Justo después de `struct TransferenciaGuardada { ... };` (antes de `struct AjustesDeVoz`), agregá:

```cpp
struct BajadaRecordada {
  red::Direccion servidor;
  cifrado::Huella::Bytes huella_servidor{};
  protocolo::IdArchivo archivo{};
  std::uint64_t tamano = 0;
  protocolo::HuellaArchivo huella{};
  std::string ruta;
};
```

## Cambio 3: el campo en Guardados

En `struct Guardados`, como último campo (después de `std::vector<TransferenciaGuardada> a_medias;`):

```cpp
  std::vector<BajadaRecordada> bajadas;
```

## Cambio 4: las funciones

Justo después de la línea `void poner_a_medias(Guardados& guardados, const ServidorGuardado& servidor, std::vector<TransferenciaGuardada> nuevas);` agregá:

```cpp
bool es_valida(const BajadaRecordada& bajada);
const BajadaRecordada* bajada_de(const Guardados& guardados, const ServidorGuardado& servidor,
                                 const protocolo::IdArchivo& archivo);
bool recordar_bajada(Guardados& guardados, const ServidorGuardado& servidor, BajadaRecordada bajada);
bool olvidar_bajada(Guardados& guardados, const ServidorGuardado& servidor, const protocolo::IdArchivo& archivo);
```

## Qué no hacer

- No cambies ninguna otra línea, ni los `#include` (todo lo que se usa ya está incluido).
- No definas las funciones acá.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

Las de `tests/prueba_guardados.cpp`, que no cambian: el archivo tiene que seguir compilando y armando y leyendo igual que hoy.
