# Pedido 66-78: `src/server/servidor.cpp`, la huella lenta atada a la huella del servidor y el tope del puente

Archivo que ya existe y es muy largo: devolvé solo bloques BUSCAR/FIN, uno por cambio, con las líneas enteras copiadas tal cual de abajo (con su sangría). No toques nada más.

Ya existen: `void sumar_huella_lenta(InvitacionNueva&, const protocolo::CodigoCorto&, const protocolo::ConfigDeRed&, const cifrado::Huella::Bytes& huella_servidor);` en `server/invitaciones.h`, y `void PuenteRelay::tope_de_conexiones(std::size_t tope);`.

## Cambio 1, en `Servidor::escuchar()`

Estas dos líneas enteras, tal como están:
```cpp
  red_local_.abrir(config_red_);
  puente_.iniciar(config_red_, identidad_,
```
pasan a ser:
```cpp
  red_local_.abrir(config_red_);
  puente_.tope_de_conexiones(opciones_.conexiones_maximas);
  puente_.iniciar(config_red_, identidad_,
```

## Cambio 2, en `Servidor::atender_invitaciones`

Estas siete líneas enteras, tal como están:
```cpp
  if (!base_.pedir([this, id = conexion.id, quien = conexion.nombre, tipo, ahora, nueva, quitar,
                    creada, config = config_red_](Base& base) -> std::function<void()> {
        base.borrar_invitaciones_vencidas(ahora);
        auto lista = nueva;
        if (lista) {
          sumar_huella_lenta(*lista, creada->codigo, config);
        }
```
pasan a ser:
```cpp
  if (!base_.pedir([this, id = conexion.id, quien = conexion.nombre, tipo, ahora, nueva, quitar, creada,
                    config = config_red_, huella = identidad_.huella().bytes()](Base& base) -> std::function<void()> {
        base.borrar_invitaciones_vencidas(ahora);
        auto lista = nueva;
        if (lista) {
          sumar_huella_lenta(*lista, creada->codigo, config, huella);
        }
```
(`huella` es una copia, no una referencia.)

Reglas: sin comentarios; no cambies ninguna otra línea.
