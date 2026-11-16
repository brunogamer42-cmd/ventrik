# Pedido 69-S06: si no se pudo renovar la clave de voz, la baja avisa al relay

Archivo a devolver entero: `src/server/servidor.cpp`. No cambia ninguna firma. `Voz::renovar` (en `voz.cpp`) ya no da de baja a la persona cuando falla: solo devuelve `std::nullopt` y deja la baja a quien la llama.

## Qué cambiar (solo esto)

1. En `void Servidor::renovar(const std::vector<std::uint32_t>& ids)`, dentro del `for`: si `conexion != nullptr` y `voz_->renovar(...)` devolvió `std::nullopt`, llamar `sin_voz(id);` (ya existe, en `servidor_relay.cpp`: le avisa al relay con `puente_.baja_de_voz(numero)` y después hace `voz_->baja(id)`). Si hubo clave, `encolar(*conexion, *clave);` como hoy.

## Qué no hacer
- No tocar ninguna otra función del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_servidor_voz_renovar.cpp` («Filtro69S05*») y los casos de voz del servidor, que tienen que seguir pasando.
