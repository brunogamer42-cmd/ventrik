# Pedido 69-S13: un código corto equivocado pasa por la protección de IP y bloque, y uno que existe se descuenta

Archivo a devolver entero: `src/server/servidor.cpp`. Solo cambia la lambda de respuesta dentro de `void Servidor::usar_invitacion(Conexion& conexion, protocolo::Presentarse presentacion, bool solo_sin_contrasena)`. No cambia ninguna firma.

## Qué pasa hoy
`codigos_malos_` sube al mandar cada pedido con código corto (también los buenos) y nunca baja; y un código equivocado no pasa por `void falla(const red::Direccion& origen)` (la protección de IP y bloques), cosa que sí hace la contraseña equivocada.

## Qué cambiar (solo esto)
1. Capturar `origen = conexion.origen` (un `red::Direccion`) en la lambda que va a la base (la que recibe `Base& base`) y pasarlo a la lambda de respuesta.
2. En la lambda de respuesta, si `es_codigo`:
   - si `resultado.uso != UsoDeInvitacion::no_existe` (también cuando `falta`): `if (codigos_malos_ > 0) { --codigos_malos_; }`;
   - si es `no_existe`: además del `castigo = anotar_fallo(ip, quien);` que ya está, `falla(origen);`.

## Qué no hacer
- No tocar ninguna otra función ni otra parte de `usar_invitacion`.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_69_servidor_invitaciones.cpp`: caso «Filtro69S04 invitaciones: los codigos equivocados bloquean esa IP…» (tres códigos equivocados desde una IP con `fallas_para_bloquear = 3` dan un evento `bloqueada`, y otra IP entra con su código), más los otros «Filtro69S04*» y los «Invitaciones: *» de `tests/prueba_servidor_invitaciones.cpp`, que tienen que seguir pasando.
