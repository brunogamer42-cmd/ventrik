# 67-19b: programa.cpp prueba desde internet y revisa puerto y firewall (src/client/ui/programa.cpp)

Archivo: `src/client/ui/programa.cpp`. El archivo es grande: devolvé solo los bloques de cambios. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Estas líneas están en el archivo tal cual, cada una una sola vez:

```cpp
#include "client/mis_servidores.h"
  void cerrar() {
      cliente::poner_a_medias(guardados_, pendiente_, archivos_->parar());
  void atender_hostear(PedidoHostear pedido) {
      crear_mi_servidor(std::move(*pedido.crear));
      atender_invitar(hostear_.invitar, pedido.invitar);
      PedidoHostear pedido = dibujar_hostear(hostear_);
  cliente::BusquedaRedLocal busqueda_{[this] { PostMessageW(ventana_.hwnd(), kMensajeNovedades, 0, 0); }};
```

Contexto (todo ya incluido por `client/ui/hostear.h` y `client/mis_servidores.h`):
- `hostear_.red` es `RedDelPaso`: `config` (`protocolo::ConfigDeRed`: `puerto`, `upnp`, `abrir_en_redes_publicas`, `relays`…), `placas` (`std::vector<red::Placa>`), `firewall` (`servidor::EstadoDelFirewall`: `puestas`, `faltan`, `apagado`, `no_se_sabe`), `tipo` (`servidor::TipoDeRed`), `sin_upnp`, `puerto_ocupado`, `probando`, `prueba` (`std::optional<cliente::PruebaDesdeInternet>`).
- `PedidoHostear` tiene `bool probar`, `bool pedir_ip` y `std::optional<protocolo::ConfigDeRed> red`.
- `red::placas()`, `servidor::tipo_de_red()`, `cliente::firewall_del_servidor(std::uint16_t puerto, bool publicas)`, `cliente::puerto_libre(std::uint16_t puerto)`, `cliente::pedir_firewall(std::uint16_t puerto, bool publicas)` (devuelve un `std::optional<ProcesoDelServidor>` que acá se descarta) y `cliente::esta_andando(const std::wstring&)` ya existen.
- `cliente::PruebaEnCurso` (en `client/probar_desde_internet.h`): `explicit PruebaEnCurso(std::function<void()> al_terminar)`, `bool empezar(PedidoDePrueba)`, `void parar()`, `std::optional<PruebaDesdeInternet> resultado()`. `cliente::PedidoDePrueba` tiene `relay` (`protocolo::RelayConocido`), `puerto`, `upnp`, `publicas`, `pedir_firewall`, `carpeta` (`std::wstring`) y `abrir` (`cliente::AbrirPuerto`, una `std::function<std::optional<protocolo::EstadoUpnp>(const protocolo::NumeroDePrueba&, const red::Direccion&)>`).
- `upnp_del_servidor_` (`protocolo::EstadoUpnp`) ya es miembro.

## Cambios

1. Include: después de `#include "client/mis_servidores.h"` agregá `#include "client/probar_desde_internet.h"`.

2. En `void cerrar() {`, la primera línea pasa a ser `    prueba_red_.parar();` (justo antes del `    if (archivos_) {` cuya línea siguiente es `      cliente::poner_a_medias(guardados_, pendiente_, archivos_->parar());`).

3. Dos métodos nuevos, justo antes de `void atender_hostear(PedidoHostear pedido) {`:
```cpp
  void revisar_red() {
    RedDelPaso& paso = hostear_.red;
    if (hostear_.configurando && carpeta_config_.empty()) {
      return;
    }
    const std::uint16_t puerto = paso.config.puerto;
    paso.placas = red::placas();
    paso.tipo = servidor::tipo_de_red();
    paso.firewall = cliente::firewall_del_servidor(puerto, paso.config.abrir_en_redes_publicas);
    paso.puerto_ocupado =
        !(hostear_.configurando && cliente::esta_andando(carpeta_config_)) && !cliente::puerto_libre(puerto);
  }

  void probar_red(std::uint16_t puerto) {
    RedDelPaso& paso = hostear_.red;
    if (paso.config.relays.empty() || (hostear_.configurando && carpeta_config_.empty())) {
      return;
    }
    cliente::PedidoDePrueba pedido;
    pedido.relay = paso.config.relays.front();
    pedido.puerto = puerto;
    pedido.upnp = paso.config.upnp && !paso.sin_upnp;
    pedido.publicas = paso.config.abrir_en_redes_publicas;
    pedido.pedir_firewall = puerto != 0 && paso.firewall == servidor::EstadoDelFirewall::faltan;
    pedido.carpeta = carpeta_config_.empty() ? raiz_servidores_ : carpeta_config_;
    if (puerto != 0 && hostear_.configurando && sala_ && sesion_ && cliente::esta_andando(carpeta_config_)) {
      pedido.abrir = [sesion = sesion_.get(), upnp = upnp_del_servidor_](
                         const protocolo::NumeroDePrueba& numero,
                         const red::Direccion&) -> std::optional<protocolo::EstadoUpnp> {
        sesion->ordenar(cliente::Orden{protocolo::EsperarPruebaDePuerto{numero}});
        return upnp;
      };
    }
    paso.probando = prueba_red_.empezar(std::move(pedido)) || paso.probando;
  }
```

4. En `atender_hostear`, el primer bloque
```cpp
    if (pedido.crear) {
      crear_mi_servidor(std::move(*pedido.crear));
    }
```
pasa a
```cpp
    if (pedido.crear) {
      revisar_red();
      if (hostear_.red.firewall == servidor::EstadoDelFirewall::faltan) {
        cliente::pedir_firewall(pedido.crear->red.puerto, pedido.crear->red.abrir_en_redes_publicas);
      }
      crear_mi_servidor(std::move(*pedido.crear));
    }
```
y justo antes de `    if (en_vivo) {` (el de la línea anterior a `      atender_invitar(hostear_.invitar, pedido.invitar);`):
```cpp
    if (pedido.pedir_ip || pedido.red || pedido.probar) {
      revisar_red();
    }
    if (pedido.pedir_ip || pedido.probar) {
      probar_red(pedido.probar ? hostear_.red.config.puerto : std::uint16_t{0});
    }
```

5. En `void cuadro()`, dentro de `if (en_hostear_) {`, antes de `PedidoHostear pedido = dibujar_hostear(hostear_);`:
```cpp
      if (auto hecho = prueba_red_.resultado()) {
        hostear_.red.prueba = std::move(*hecho);
        hostear_.red.probando = false;
        revisar_red();
      }
```

6. Miembro nuevo, la última línea de la clase, después de `cliente::BusquedaRedLocal busqueda_{...};`:
```cpp
  cliente::PruebaEnCurso prueba_red_{[this] { PostMessageW(ventana_.hwnd(), kMensajeNovedades, 0, 0); }};
```

## Reglas
Ya existe un miembro `prueba_` (la prueba de audio, `std::unique_ptr<cliente::PruebaDeAudio>`): no lo toques ni lo renombres; el nuevo se llama `prueba_red_`.
Sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; textos visibles solo de lang/; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: el estado y los pedidos tienen la forma del contrato» (sirve para compilar todo el programa).
