# Pedido 66-64: `src/relay/consultas_programa.cpp`, devolver la prueba con el código encontrado

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Donde se arma la respuesta a la búsqueda de un código:
```cpp
  protocolo::RelayCodigo respuesta;
  respuesta.huella_servidor = encontrado->huella;
  consulta.conexion.mandar(respuesta);
```
agregá entre la segunda y la tercera línea:
```cpp
  respuesta.prueba = contexto.codigos.prueba_de(pedido->huella_lenta);
```
`Codigos::prueba_de(const HuellaLenta&) const` ya existe en `relay/codigos.h` y devuelve la prueba que el servidor mandó al anotar el código. `protocolo::RelayCodigo` ya trae `std::array<std::uint8_t, protocolo::kBytesPruebaLenta> prueba`.

Reglas: sin comentarios; no cambies includes ni nada más.
