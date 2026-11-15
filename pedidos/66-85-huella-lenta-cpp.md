# Pedido 66-85: `src/common/protocol/huella_lenta.cpp`, se va la huella lenta atada al relay

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Borrá entera la función de dos argumentos `huella_lenta(const CodigoCorto& codigo, const cifrado::Huella::Bytes& huella_relay)` (la que usa `huella_relay` como sal). Quedan sin tocar `huella_lenta(const CodigoCorto&)`, `prueba_lenta` y `prueba_lenta_valida`. Si algún include queda sin usar, se puede dejar.

Reglas: sin comentarios; no cambies ninguna otra línea.
