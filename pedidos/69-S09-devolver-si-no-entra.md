# Pedido 69-S09: si la entrada falla después de usar la invitación, el uso se devuelve

Archivo a devolver: `src/server/servidor.cpp`. No cambia ninguna firma. `base.h` ya tiene `bool Base::devolver_invitacion(std::uint32_t id, const ClaveDeUsuario& quien);` (resta el uso, vuelve a habilitar la de un solo uso y borra la última línea de uso de esa persona; corre en el hilo de la base).

## Qué pasa hoy (en `void Servidor::usar_invitacion(Conexion& conexion, protocolo::Presentarse presentacion, bool solo_sin_contrasena)`)
La lambda de respuesta (la de adentro, que vuelve al hilo del servidor) recibe `resultado` de `base.usar_invitacion`. Si `resultado.uso == UsoDeInvitacion::usada`, el uso ya quedó gastado en la base. Pero la persona puede no terminar de entrar:
- la conexión ya no está (`encontrada == conexiones_.end()`), o
- `continuar_presentacion(pidio, std::move(guardada), std::nullopt);` la rechaza (demasiadas identidades nuevas por IP, nombre en uso, servidor lleno, etc.). Todo lo que hace esa llamada es sincrónico: si la admite, al volver `pidio.estado == Estado::conectada`; si no, no.

En esos dos casos la invitación queda gastada (y la de un solo uso, anulada) sin que nadie haya entrado.

## Qué cambiar (solo esto, y solo dentro de esa lambda de respuesta)
1. Al principio de la lambda, una lambda local:
   ```
   const auto devolver = [this, id = resultado.id, quien] {
     base_.pedir([this, id, quien](Base& base) -> std::function<void()> {
       base.devolver_invitacion(id, quien);
       return [this] { pedir_codigos(); };
     });
   };
   ```
   (`quien` ya está capturado en la lambda de respuesta.)
2. Si `encontrada == conexiones_.end()` y `resultado.uso == UsoDeInvitacion::usada`: `devolver();` antes del `return;`.
3. Después de `continuar_presentacion(pidio, std::move(guardada), std::nullopt);` (dentro del `if (resultado.uso == UsoDeInvitacion::usada)`), si `pidio.estado != Estado::conectada`: `devolver();`. Después, `return;` como hoy.

## Qué no hacer
- No tocar ninguna otra función ni el resto de la lambda (el contador de códigos, el castigo, los motivos).
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. No anotar en el registro ni el código, ni el secreto ni su HMAC.

## El código de hoy de esa lambda (no hace falta pedirlo con LEER: es este, tal cual está en el archivo)
```cpp
        return [this, marca, es_codigo, quien, ip, falta, resultado, origen] {
          if (resultado.uso == UsoDeInvitacion::usada) {
            pedir_codigos();
          }
          std::uint16_t castigo = 0;
          if (es_codigo) {
            if (resultado.uso != UsoDeInvitacion::no_existe) {
              if (codigos_malos_ > 0) {
                --codigos_malos_;
              }
            } else {
              castigo = anotar_fallo(ip, quien);
              falla(origen);
            }
          }
          const auto encontrada = std::find_if(conexiones_.begin(), conexiones_.end(), [marca](const auto& otra) {
            return otra->estado == Estado::comprobando && otra->marca == marca && !otra->terminar && otra->esperando;
          });
          if (encontrada == conexiones_.end()) {
            return;
          }
          Conexion& pidio = **encontrada;
          protocolo::Presentarse guardada = std::move(*pidio.esperando);
          pidio.esperando.reset();
          pidio.estado = Estado::presentando;
          if (resultado.uso == UsoDeInvitacion::usada) {
            pidio.invitacion_usada = true;
            pidio.temporal = resultado.temporal;
            continuar_presentacion(pidio, std::move(guardada), std::nullopt);
            return;
          }
```
Devolvé solo los bloques que cambian ese pedazo, con el formato de bloques que se te pide más abajo.

## Prueba
`tests/prueba_69_servidor_invitaciones.cpp`, caso «Filtro69S09 invitaciones: si la entrada falla despues de usar la invitacion, el uso se devuelve» (con una identidad nueva por IP, Carla es rechazada por `demasiadas` con las dos invitaciones; después Dani y Eli entran desde otras IPs con esas mismas invitaciones y cada una muestra un solo uso), más los «Filtro69S04*» y los «Invitaciones: *», que tienen que seguir pasando.
