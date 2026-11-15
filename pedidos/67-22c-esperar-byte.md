# 67-22c: la prueba desde internet espera el byte sin trabarse al cancelar (src/client/prueba_en_curso.cpp)

Archivo: `src/client/prueba_en_curso.cpp`. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Contexto: `ProcesoDelServidor` tiene `bool hay_byte() const` (no espera: dice si ya hay un byte para leer), `std::optional<protocolo::SalidaServidor> esperar(std::chrono::milliseconds plazo) const` (espera hasta `plazo` a que el proceso termine; devuelve algo si terminó) y `std::optional<std::uint8_t> leer_byte() const` (se queda esperando hasta que llega un byte o se cierra la salida). `cortar_` es el `std::atomic<bool>` que pone `cancelar()`. Hoy, dentro de la lambda `abrir` de `PruebaEnCurso::trabajar`, `leer_byte()` puede quedarse esperando hasta 30 segundos (el servidor está abriendo el UPnP) y `parar()` no puede cortarlo.

## Cambio

En la lambda `abrir`, la línea
```cpp
      const auto byte = servidor->leer_byte();
```
pasa a ser estas tres líneas:
```cpp
      while (!cortar_ && !servidor->hay_byte() && !servidor->esperar(std::chrono::milliseconds(100))) {}
      if (cortar_) return std::nullopt;
      const auto byte = servidor->leer_byte();
```

## Reglas
Sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_hostear_red.cpp`: las de «Prueba en curso: …».
