# 67-22b: definir ProcesoDelServidor::hay_byte (src/client/mis_servidores.cpp)

Archivo: `src/client/mis_servidores.cpp`. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Contexto: `ProcesoDelServidor` tiene el miembro `salida_` (`std::unique_ptr<std::remove_pointer_t<HANDLE>, decltype(&CloseHandle)>`), la punta de lectura de una tubería anónima con la salida del proceso; vale `nullptr` si se lanzó sin salida. `mis_servidores.h` ya declara `bool hay_byte() const;`. Tiene que decir, sin quedarse esperando, si ya hay al menos un byte para leer.

## Cambio

Justo antes de `void ProcesoDelServidor::terminar() const {` agregá:
```cpp
bool ProcesoDelServidor::hay_byte() const {
  DWORD hay = 0;
  return salida_ && PeekNamedPipe(salida_.get(), nullptr, 0, nullptr, &hay, nullptr) != 0 && hay > 0;
}

```

## Reglas
Sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_hostear_red.cpp`: «Lanzar el servidor: lee el byte de listo, lo termina y sabe si el puerto está ocupado».
