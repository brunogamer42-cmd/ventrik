# Pedido 66-51: `src/client/sesion.h`, entrar con un código corto por el relay

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

1. En `struct IntentoDeConexion`, después de `red::Direccion destino;`, agregá:
```cpp
  bool por_relay = false;
  std::optional<cifrado::Huella::Bytes> huella_del_codigo;
```
2. En `struct OpcionesSesion`, después de `std::function<void()> al_haber_novedades;`, agregá:
```cpp
  std::optional<protocolo::CodigoCorto> buscar_codigo;
  std::optional<protocolo::RelayConocido> relay_del_codigo;
```
(`protocolo::CodigoCorto` y `protocolo::RelayConocido` ya llegan por `client/conexion.h`, que incluye `common/protocol/caminos.h`; `<optional>` ya está.) Los usa `sesion.cpp` en otro pedido. `huella_del_codigo` es la huella del servidor que dio el relay al buscar un código corto (el programa la necesita para guardar el servidor); sin código queda vacía.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
