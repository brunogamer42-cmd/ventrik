# Pedido 69-T05: `ventrik_servidor.exe` sin `--puerto` usa el puerto guardado

Archivo a devolver entero: `src/server/main.cpp`. Tres cambios chicos en `main`, nada más. `Opciones::puerto_de_la_config` ya existe en `servidor.h` y `Servidor::abrir_sockets` ya lo respeta; `Servidor::puerto()` devuelve el puerto que se intentó abrir.

## Cambios
1. Junto a `std::uint16_t puerto = ventrik::red::kPuertoPredeterminado;` agregar `bool puerto_pedido = false;`.
2. En el `if (opcion == L"--puerto" && hay_valor && ventrik::servidor::leer_puerto(argumentos[i + 1], puerto)) {` poner `puerto_pedido = true;` antes de `++i;`.
3. Después de `opciones.escuchar = {local ? 0x7F000001u : 0u, puerto};` agregar `opciones.puerto_de_la_config = !puerto_pedido;`.
4. En el mensaje de error de `if (!servidor.escuchar())`, `std::to_string(puerto)` pasa a `std::to_string(servidor.puerto())`.

## Qué no hacer
- Ningún otro cambio. Sin comentarios.

## Prueba
`PuertoGuardadoExe69*` en `tests/prueba_69_puerto_exe.cpp`: lanza `ventrik_servidor.exe` de verdad, sin `--puerto` (debe abrir el guardado) y con `--puerto` (debe abrir el pedido).
