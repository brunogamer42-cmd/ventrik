# Pedido 66-75: `src/server/crear.cpp`, código inválido rechazado y huella lenta atada a la huella del servidor

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

Ya existen: `void sumar_huella_lenta(InvitacionNueva&, const protocolo::CodigoCorto&, const protocolo::ConfigDeRed&, const cifrado::Huella::Bytes& huella_servidor);` (en `server/invitaciones.h`), `std::string protocolo::codigo_a_texto(const CodigoCorto&)` (en `common/protocol/caminos.h`, da vacío si el código tiene letras fuera de A-Z y 2-7), `cifrado::borrar(gsl::span<std::uint8_t>)` (en `common/cifrado/secreto.h`, que llega por `server/invitaciones.h`) y `mbedtls_platform_zeroize`.

1. En el namespace anónimo, antes de `guardar_invitacion`, agregá:
```cpp
bool codigo_valido(const protocolo::CodigoCorto& codigo) {
  std::string texto = protocolo::codigo_a_texto(codigo);
  const bool valido = !texto.empty();
  mbedtls_platform_zeroize(texto.data(), texto.size());
  return valido;
}
```
(sumá `#include <string>` y `#include <mbedtls/platform_util.h>` si no están).
2. `guardar_invitacion` recibe un cuarto parámetro `const cifrado::Huella::Bytes& huella_servidor` y:
   - llama `sumar_huella_lenta(*invitacion, nuevo.invitacion->codigo, nuevo.red, huella_servidor);`
   - guarda el resultado de `invitacion && base.crear_invitacion(*invitacion, ahora)` en un `const bool guardada`, después, si `invitacion && invitacion->huella_lenta`, hace `cifrado::borrar(*invitacion->huella_lenta);`, y devuelve `guardada`.
3. En `crear_servidor`, en el `if` que devuelve `Creado::datos_rotos` (el que mira `es_valida(nuevo.seguridad)`, ..., `es_opciones_de_invitacion_validas`), la última condición pasa a ser
`(nuevo.invitacion && (!protocolo::es_opciones_de_invitacion_validas(nuevo.invitacion->opciones) || !codigo_valido(nuevo.invitacion->codigo)))`.
4. La llamada `guardar_invitacion(*base, *boveda, nuevo)` pasa a ser `guardar_invitacion(*base, *boveda, nuevo, identidad->huella().bytes())` (ahí `identidad` ya es válida: sin ella `archivo_clave` es nulo y se volvió antes).

Reglas: sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; solo funciones de Windows XP; C++17 de VS 2017.
