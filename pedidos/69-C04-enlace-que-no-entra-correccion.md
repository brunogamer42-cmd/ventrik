# Pedido 69-C04: corrección del borrador de 69-C03

Archivo a devolver entero: `src/common/protocol/enlaces.cpp`. Partí del borrador `pedidos/69-C03-borrador-enlaces.cpp` (en el contexto), que ya pasa las pruebas, y cambiá SOLO esto:

1. En `std::string armar_enlace(const EnlaceDeInvitacion& enlace)`, `return *resultado;` copia el texto que lleva el secreto y deja la copia de adentro del `std::optional` liberada sin borrar. Devolverlo moviéndolo: `return std::move(*resultado);`.

Nada más cambia: el resto del borrador queda idéntico, línea por línea. Sin comentarios.

## Prueba
`tests/prueba_enlaces.cpp`, los mismos casos de enlaces de 69-C03.
