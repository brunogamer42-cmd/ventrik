# Pedido 66-35: `src/server/servidor_red.cpp`, dos líneas

Archivo que ya existe: cambiá solo estas dos líneas, con bloques BUSCAR/REEMPLAZAR. Nada más.

1. En `Servidor::atender_control_udp`, `    puente_.atender_udp(*control, origen, ahora);` pasa a `    puente_.atender_control(*control, origen, ahora);` (`PuenteRelay::atender_control(const protocolo::ControlUdp&, const red::Direccion&, Instante)`, en server/puente_relay.h).
2. En `Servidor::atender_red`, `  puente_.atender(ahora);` pasa a `  atender_puente(ahora);` (`void Servidor::atender_puente(Instante ahora)`, privada declarada en server/servidor.h).

## Qué no hacer

- Nada de comentarios. No toques ninguna otra línea ni agregues includes.
