# Pedido 66-42: `src/client/conexion.h`, opciones para entrar por el relay

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

El programa va a poder entrar a un servidor por un relay (un intermediario que reenvía los bytes). Este pedido solo agrega las declaraciones; la función nueva se define en `src/client/conexion_relay.cpp`, en otro pedido.

1. Agregá `#include "common/protocol/caminos.h"` junto a los otros includes de `common/protocol/` (en orden alfabético: antes de `common/protocol/marcos.h`).
2. En `struct OpcionesConexion`, al final (después de `std::optional<cifrado::Huella> original;`), agregá exactamente:
   ```cpp
   std::optional<protocolo::Camino> relay;
   bool sin_directos = false;
   ```
3. En `enum class EstadoConexion`, al final (después de `solo_con_invitacion,`), agregá `codigo_no_esta,` y `sin_relay,` (cada uno en su línea, en ese orden).
4. En `struct ResultadoConexion`, al final (después de `red::Direccion destino;`), agregá `bool por_relay = false;`.
5. Después de la declaración de `abrir_conexion_de_archivos` y antes de `interpretar_presentacion`, declará:
   ```cpp
   std::optional<red::Conectado> abrir_por_relay(const protocolo::Camino& relay, const cifrado::Huella& huella,
                                                 const OpcionesConexion& opciones);
   ```

Reglas: sin comentarios; no cambies ninguna otra declaración ni el orden de lo que ya está; no definas la función acá; nada de memcpy/strcpy/sprintf/new/delete.
