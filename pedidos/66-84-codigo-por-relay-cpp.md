# Pedido 66-84: `src/client/codigo_por_relay.cpp`, el programa solo cree la huella que el relay no pudo inventar

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

Ya existen en `common/protocol/huella_lenta.h` (incluido), namespace `ventrik::protocolo`:
```cpp
using PruebaLenta = std::array<std::uint8_t, kBytesPruebaLenta>;
struct CodigoLento {
  std::array<std::uint8_t, kBytesHuellaLenta> busqueda{};
  PruebaLenta clave{};
  ~CodigoLento() { cifrado::borrar(clave); }
};
std::optional<CodigoLento> huella_lenta(const CodigoCorto& codigo);
bool prueba_lenta_valida(const CodigoLento& lento, const cifrado::Huella::Bytes& huella_servidor,
                         const PruebaLenta& prueba);
```
y `protocolo::RelayCodigo` trae `huella_servidor` y `prueba` (`PruebaLenta`).

1. `terminar` recibe `std::optional<protocolo::CodigoLento>& lento` en vez de la `lenta` de hoy: si hay, borra `lento->busqueda` con `cifrado::borrar` y hace `lento.reset()` (la clave se borra sola). Lo de `pedido` queda igual.
2. En `buscar_codigo`: `auto lento = protocolo::huella_lenta(codigo);` (sin el relay); si no salió, `{Busqueda::sin_relay, {}}` como hoy. Todas las llamadas a `terminar` pasan `lento`.
3. Al quedar cifrada: `pedido = protocolo::RelayBuscarCodigo{lento->busqueda};`.
4. Al recibir `relay_codigo`, si `mensaje && pedido && consulta.huella_confirmada()`:
   - si `protocolo::prueba_lenta_valida(*lento, mensaje->huella_servidor, mensaje->prueba)`, devuelve `encontrado` con `mensaje->huella_servidor` como hoy;
   - si no, devuelve `terminar(lento, pedido, {Busqueda::no_esta, {}})`: el relay dio una huella que no corresponde al código, así que es como si el código no estuviera y nunca se conecta.
   Si no se cumple el `if` de afuera, sigue siendo `sin_relay`.
5. Que no dé vueltas a toda máquina: antes de `consulta.avanzar(...)` guardá `const auto antes = consulta.ultimo_dato();`, y la condición `if (recien_cifrada || consulta.datos_guardados())` pasa a ser `if (recien_cifrada || (consulta.datos_guardados() && consulta.ultimo_dato() != antes))`. Si quedan datos guardados pero esa vuelta no avanzó nada, espera en el socket como el resto del bucle. (`relay::ConexionDeConsulta::ultimo_dato()` ya existe: devuelve el `Instante` de la última lectura o escritura que avanzó.)

Reglas: sin comentarios; nada de memcpy ni new/delete; nunca registrar ni guardar el código, la búsqueda ni la clave; C++17 de VS 2017.
