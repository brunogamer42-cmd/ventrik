# Pedido 69-S05: si renovar la clave de voz falla, la persona no se da de baja sola

Archivo a devolver entero: `src/server/voz.cpp`. No cambia ninguna firma.

## Qué pasa hoy
`Voz::renovar` hace `baja(id)` cuando no consigue clave nueva. El servidor no se entera del número que tenía y no le avisa al relay, que sigue con ese número muerto. El arreglo: `renovar` solo devuelve `std::nullopt` y deja a la persona como está; quien la llama (`Servidor::renovar`, en otro pedido) hace la baja completa con `sin_voz`, que sí avisa al relay.

## Qué cambiar (solo esto)

1. En `std::optional<protocolo::ClaveVoz> Voz::renovar(std::uint32_t id, Instante ahora, const Derivar& derivar)`: sacar el `if (!clave) { baja(id); }`. Queda: buscar la persona y devolver `nueva_clave(*persona, ahora, derivar)` si existe, o `std::nullopt` si no.

## Qué no hacer
- No tocar ninguna otra función del archivo (tampoco `nueva_clave` ni `baja`).
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_servidor_voz_renovar.cpp`, caso «Filtro69S05 voz del servidor: si renovar la clave falla, la persona conserva su numero hasta la baja».
