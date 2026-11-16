# Pedido 69-S04: el tope general de códigos cortos cuenta al mandar el pedido y sale de las opciones

Archivo a devolver entero: `src/server/servidor.cpp`. Solo cambia `void Servidor::usar_invitacion(Conexion& conexion, protocolo::Presentarse presentacion, bool solo_sin_contrasena)` y una constante. No cambia ninguna firma. `servidor.h` ya tiene en `Opciones` el campo `std::uint32_t codigos_malos_por_minuto = 200;`.

## Qué pasa hoy
- Un solo contador para todo el servidor (`codigos_malos_`, tope `kTopeDeCodigosMalos = 20` por minuto) que sube recién cuando vuelve la respuesta de la base: una ráfaga de pedidos simultáneos pasa toda el control.

## Qué cambiar (solo esto)
1. Borrar la constante `kTopeDeCodigosMalos` (línea 44) y usar `opciones_.codigos_malos_por_minuto` en su lugar.
2. La espera antes de ir a la base, solo si `es_codigo` (con enlace sigue siendo 0): el mayor (`std::max`) entre `segundos_de_espera(ip, presentacion.clave)` y, si `codigos_malos_ >= opciones_.codigos_malos_por_minuto`, los segundos que faltan del minuto (la misma cuenta con `std::chrono::ceil` que hay hoy; si no se pasó el tope, 0). Si la espera no es 0, `rechazar_presentacion(conexion, MotivoPresentacion::esperar, espera)` como hoy.
3. El contador sube al mandar el pedido: justo después de que `base_.pedir(...)` devolvió true (antes de `conexion.estado = Estado::comprobando;`), si `es_codigo`, `++codigos_malos_`, y si quedó igual a `opciones_.codigos_malos_por_minuto`, `anotar({protocolo::Seguridad::codigos_invalidos, ahora_ms(), {}, {}});`.
4. En la lambda de respuesta, dentro de `if (es_codigo && resultado.uso == UsoDeInvitacion::no_existe)`, queda solo `castigo = anotar_fallo(ip, quien);`: se borran el `++codigos_malos_` y su `anotar` (pasaron al punto 3).

## Qué no hacer
- No tocar ninguna otra función ni otra parte de `usar_invitacion`.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. No anotar en el registro ni el código ni su HMAC.

## Prueba
`tests/prueba_69_servidor_invitaciones.cpp`: los casos «Filtro69S04 invitaciones: pasado el tope general…» (pasado el tope, todo código espera pero el enlace entra, y se anota una sola vez) y «Filtro69S04 invitaciones: una rafaga…» (diez códigos equivocados a la vez con tope 4: cuatro inválidos y seis a esperar), más los «Invitaciones: *» de `tests/prueba_servidor_invitaciones.cpp`, que tienen que seguir pasando.
