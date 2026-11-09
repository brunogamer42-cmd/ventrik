# Pedido: la pantalla del servidor sabe de los archivos ya bajados (servidor.h)

Archivo: `src/client/ui/servidor.h` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Solo se agregan campos y una constante.

## Por qué

Ventrik recuerda los archivos que bajó. Al volver a entrar, la pantalla pide comprobar la huella de cada archivo del chat que no tiene vista del motor, y dibuja su tarjeta a partir de lo recordado (`cliente::VistaDeArchivo` con `Fase::lista`, `Fase::comprobando` o `Fase::fallo`). Si al abrir el archivo cambió o no se pudo comprobar, el aviso de abrir tiene dos variantes nuevas.

## Cambios, y nada más

1. Después de `constexpr std::size_t kTopeAvisosDeSeguridad = 100;`:

```cpp
constexpr std::size_t kTopeComprobados = 4096;
```

2. En `struct PantallaServidor`, justo después de `std::vector<cliente::VistaDeArchivo> archivos;`:

```cpp
  std::vector<cliente::VistaDeArchivo> recordados;
  std::set<protocolo::IdArchivo> comprobados;
```

   y justo después de `bool por_abrir_sin_marca = false;`:

```cpp
  bool por_abrir_sin_huella = false;
  bool por_abrir_cambio = false;
```

3. En `struct Tarjeta`, después de `bool sin_marca = false;`:

```cpp
  bool sin_huella = false;
```

4. En `struct PedidoServidor`, después de `std::optional<std::wstring> abrir;`:

```cpp
  bool abrir_sin_huella = false;
  std::vector<protocolo::Adjunto> comprobar;
```

## Qué no hacer

- No cambies ninguna otra línea ni los `#include` (`<set>`, `<vector>` y los tipos ya están).
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

Las de `tests/prueba_pantallas.cpp` sobre tarjetas de archivos, que no cambian: todo tiene que seguir compilando y andando igual.
