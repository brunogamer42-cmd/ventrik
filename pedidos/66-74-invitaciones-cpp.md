# Pedido 66-74: `src/server/invitaciones.cpp`, búsqueda y prueba del código corto atadas a la huella del servidor

Archivo que ya existe: devolvelo entero. La `sumar_huella_lenta` de tres argumentos queda exactamente como está (se borra en otro pedido); agregá después de ella la de cuatro.

Ya existen:
- en `server/invitaciones.h`: `void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red, const cifrado::Huella::Bytes& huella_servidor);`
- en `common/protocol/huella_lenta.h` (ya incluido): `struct CodigoLento { std::array<std::uint8_t, kBytesHuellaLenta> busqueda; PruebaLenta clave; ~CodigoLento() borra la clave; };`, `std::optional<CodigoLento> huella_lenta(const CodigoCorto& codigo);` y `std::optional<PruebaLenta> prueba_lenta(const PruebaLenta& clave, const cifrado::Huella::Bytes& huella_servidor);` (`PruebaLenta` = `std::array<std::uint8_t, 32>`).
- en `InvitacionNueva`: `std::optional<std::array<std::uint8_t, 32>> huella_lenta;` y `std::array<std::uint8_t, 32> prueba_lenta{};`.

La de cuatro:
1. Si `!red.usar_relay || red.relays.empty()`, vuelve sin tocar nada (igual que la de tres).
2. `const auto lento = protocolo::huella_lenta(codigo);` si no salió, vuelve sin tocar nada.
3. `const auto prueba = protocolo::prueba_lenta(lento->clave, huella_servidor);` si no salió, vuelve sin tocar nada.
4. `nueva.huella_lenta = lento->busqueda;` y `nueva.prueba_lenta = *prueba;`. No toca `relay_lenta`.

La clave se borra sola al destruirse `lento`.

Reglas: sin comentarios; nada de memcpy; no cambies includes ni otras funciones.
