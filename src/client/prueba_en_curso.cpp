#include "client/probar_desde_internet.h"
#include <chrono>
#include <system_error>
#include <utility>
#include <vector>
#include "client/mis_servidores.h"
#include "common/protocol/hostear.h"

namespace ventrik::cliente {

PruebaEnCurso::PruebaEnCurso(std::function<void()> al_terminar)
    : al_terminar_(std::move(al_terminar)) {}

PruebaEnCurso::~PruebaEnCurso() {
  parar();
}

bool PruebaEnCurso::empezar(PedidoDePrueba pedido) {
  if (probando_ && !cortar_) return false;
  if (hilo_.joinable()) hilo_.join();
  cortar_ = false;
  cancelar_.vaciar();
  {
    std::lock_guard<std::mutex> cerrado(candado_);
    resultado_.reset();
  }
  probando_ = true;
  try {
    hilo_ = std::thread([this, pedido = std::move(pedido)]() mutable {
      trabajar(pedido);
    });
  } catch (const std::system_error&) {
    probando_ = false;
    return false;
  }
  return true;
}

void PruebaEnCurso::cancelar() {
  cortar_ = true;
  cancelar_.despertar();
}

void PruebaEnCurso::parar() {
  cancelar();
  if (hilo_.joinable()) hilo_.join();
}

std::optional<PruebaDesdeInternet> PruebaEnCurso::resultado() {
  std::lock_guard<std::mutex> cerrado(candado_);
  return std::exchange(resultado_, std::nullopt);
}

void PruebaEnCurso::trabajar(const PedidoDePrueba& pedido) {
  if (pedido.pedir_firewall) {
    auto permiso = pedir_firewall(pedido.puerto, pedido.publicas);
    if (permiso) {
      while (!cortar_ && !permiso->esperar(std::chrono::milliseconds(100))) {}
    }
  }

  std::optional<ProcesoDelServidor> servidor;
  AbrirPuerto abrir = pedido.abrir;
  if (!abrir) {
    abrir = [&](const protocolo::NumeroDePrueba& numero, const red::Direccion& relay)
        -> std::optional<protocolo::EstadoUpnp> {
      protocolo::PedidoProbarPuerto datos;
      datos.puerto = pedido.puerto;
      datos.upnp = pedido.upnp;
      datos.numero = numero;
      datos.relays = {relay};
      servidor = ProcesoDelServidor::lanzar_con_salida(exe_del_servidor(), {L"--probar-puerto", pedido.carpeta},
                                                       protocolo::armar_probar_puerto(datos));
      if (!servidor) return std::nullopt;
      while (!cortar_ && !servidor->hay_byte() && !servidor->esperar(std::chrono::milliseconds(100))) {}
      if (cortar_) return std::nullopt;
      const auto byte = servidor->leer_byte();
      if (!byte || *byte > static_cast<std::uint8_t>(protocolo::EstadoUpnp::fallo)) {
        return std::nullopt;
      }
      return static_cast<protocolo::EstadoUpnp>(*byte);
    };
  }

  PruebaDesdeInternet hecho =
      cortar_ ? PruebaDesdeInternet{Alcance::sin_relay, std::nullopt, protocolo::EstadoUpnp::apagado}
              : probar_desde_internet(pedido.relay, pedido.puerto, abrir, kPlazoDeLaPrueba, &cancelar_.socket(), pedido.por_directorio);

  if (servidor) servidor->terminar();

  {
    std::lock_guard<std::mutex> cerrado(candado_);
    resultado_ = std::move(hecho);
  }
  probando_ = false;
  if (al_terminar_) al_terminar_();
}

}

