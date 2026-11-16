# Pedido: la primera invitación respeta "Ocultar mi IP" y lleva el relay (3 de 3)

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio de un bloque; nada más.

## Dónde

En la función `preparar_invitar(PantallaInvitar& pantalla)` de la clase `Programa`, la línea

```cpp
      a_la_vista(pantalla, 0, primera_->secreto, primera_->codigo, protocolo::Caminos{}, primera_->opciones);
```

## Cambio

Cambiá `protocolo::Caminos{}` por los caminos armados desde la configuración de red guardada al crear el servidor:

```cpp
      a_la_vista(pantalla, 0, primera_->secreto, primera_->codigo,
                 cliente::caminos_de_primera(red_de_primera_, cliente::direcciones_para_invitar(red::placas(), pendiente_.direccion.puerto)),
                 primera_->opciones);
```

Ya existen: el miembro `protocolo::ConfigDeRed red_de_primera_;` y, en `client/invitacion.h` (ya incluido), `protocolo::Caminos caminos_de_primera(const protocolo::ConfigDeRed& config, const std::vector<red::Direccion>& directas);` y `std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);`.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
