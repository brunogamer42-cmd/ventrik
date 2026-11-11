#include "relay/prueba.h"
#include "common/cifrado/huella.h"
#include "relay/enchufes.h"
#include <algorithm>
#include <chrono>

namespace ventrik::relay {
namespace {
bool esperando(bool pedido, protocolo::ResultadoDePrueba resultado) {
  return pedido && resultado == protocolo::ResultadoDePrueba::no_probado;
}
bool iguales(const std::array<std::uint8_t, 32>& a, const std::array<std::uint8_t, 32>& b) {
  return cifrado::Huella(a) == cifrado::Huella(b);
}
}
void PruebasDePuerto::eco_udp(const red::Direccion& origen, gsl::span<const std::uint8_t> datagrama) {
  const auto control = protocolo::leer_control_udp(datagrama);
  const red::Direccion desde = red::normalizada(origen);
  for (auto& prueba : pruebas_) {
    if (prueba->probando && esperando(prueba->udp, prueba->resultado.udp) && desde == prueba->destino) {
      prueba->resultado.udp =
          control && control->tipo == protocolo::TipoDeControlUdp::prueba && iguales(control->valor, prueba->numero)
              ? protocolo::ResultadoDePrueba::anda
              : protocolo::ResultadoDePrueba::numero_malo;
      break;
    }
  }
}
std::vector<PruebaTerminada> PruebasDePuerto::avanzar(const red::Socket& udp4, const red::Socket& udp6, Instante ahora) {
  std::vector<PruebaTerminada> terminadas;
  for (auto& prueba : pruebas_) {
    if (!prueba->probando) {
      continue;
    }
    avanzar_tcp(*prueba, ahora);
    avanzar_udp(*prueba, udp4, udp6, ahora);
    if (!esperando(prueba->tcp, prueba->resultado.tcp) && !esperando(prueba->udp, prueba->resultado.udp)) {
      terminadas.push_back(PruebaTerminada{prueba->consulta, prueba->resultado});
    }
  }
  pruebas_.erase(std::remove_if(pruebas_.begin(), pruebas_.end(),
                                [ahora](const std::unique_ptr<Prueba>& prueba) {
                                  return (!prueba->probando && ahora >= prueba->vence) ||
                                         (prueba->probando && !esperando(prueba->tcp, prueba->resultado.tcp) &&
                                          !esperando(prueba->udp, prueba->resultado.udp));
                                }),
                 pruebas_.end());
  return terminadas;
}
void PruebasDePuerto::avanzar_tcp(Prueba& prueba, Instante ahora) {
  if (!esperando(prueba.tcp, prueba.resultado.tcp)) {
    return;
  }
  auto terminar = [&prueba](protocolo::ResultadoDePrueba r) {
    prueba.resultado.tcp = r;
    prueba.conexion = red::Socket();
  };
  if (ahora >= prueba.fin_tcp) {
    terminar(protocolo::ResultadoDePrueba::no_responde);
    return;
  }
  if (!prueba.enviado) {
    switch (red::revisar_conexion(prueba.conexion)) {
      case red::Conectando::esperar:
        return;
      case red::Conectando::fallo:
        terminar(protocolo::ResultadoDePrueba::no_responde);
        return;
      case red::Conectando::listo:
        break;
    }
    const auto saludo = protocolo::armar_saludo(protocolo::SaludoBinario{protocolo::ClaseDeSaludo::prueba, prueba.numero});
    const auto ido = enviar_tcp(prueba.conexion, saludo);
    if (!ido || *ido != saludo.size()) {
      terminar(protocolo::ResultadoDePrueba::no_responde);
      return;
    }
    prueba.enviado = true;
  }
  const Leido leido =
      recibir_tcp(prueba.conexion, gsl::span<std::uint8_t>(prueba.eco).subspan(static_cast<std::ptrdiff_t>(prueba.juntado)));
  switch (leido.estado) {
    case Lectura::esperar:
      return;
    case Lectura::cerrado:
      terminar(prueba.juntado == 0 ? protocolo::ResultadoDePrueba::no_responde
                                   : protocolo::ResultadoDePrueba::numero_malo);
      return;
    case Lectura::datos:
      prueba.juntado += leido.largo;
      break;
  }
  if (prueba.juntado == prueba.eco.size()) {
    const auto saludo = protocolo::leer_saludo(prueba.eco);
    terminar(saludo && saludo->clase == protocolo::ClaseDeSaludo::prueba && iguales(saludo->valor, prueba.numero)
                 ? protocolo::ResultadoDePrueba::anda
                 : protocolo::ResultadoDePrueba::numero_malo);
  }
}
void PruebasDePuerto::avanzar_udp(Prueba& prueba, const red::Socket& udp4, const red::Socket& udp6, Instante ahora) {
  if (!esperando(prueba.udp, prueba.resultado.udp)) {
    return;
  }
  if (ahora >= prueba.fin_udp) {
    prueba.resultado.udp = protocolo::ResultadoDePrueba::no_responde;
    return;
  }
  if (prueba.envios_udp < 3 && ahora >= prueba.proximo_udp) {
    red::enviar_a(prueba.destino.familia == red::Familia::ipv6 ? udp6 : udp4, prueba.destino,
                  protocolo::armar_control_udp(protocolo::ControlUdp{protocolo::TipoDeControlUdp::prueba, prueba.numero}));
    ++prueba.envios_udp;
    prueba.proximo_udp = ahora + std::chrono::seconds(1);
  }
}
void PruebasDePuerto::poner_en(Listos& listos) const {
  for (const auto& prueba : pruebas_) {
    if (prueba->probando && esperando(prueba->tcp, prueba->resultado.tcp) && prueba->conexion.valido()) {
      poner(listos, prueba->conexion, prueba->enviado, !prueba->enviado);
    }
  }
}
Instante PruebasDePuerto::proximo_plazo() const {
  Instante plazo = Instante::max();
  for (const auto& prueba : pruebas_) {
    if (!prueba->probando) {
      plazo = std::min(plazo, prueba->vence);
      continue;
    }
    if (esperando(prueba->tcp, prueba->resultado.tcp)) {
      plazo = std::min(plazo, prueba->fin_tcp);
    }
    if (esperando(prueba->udp, prueba->resultado.udp)) {
      plazo = std::min(plazo, prueba->fin_udp);
      if (prueba->envios_udp < 3) {
        plazo = std::min(plazo, prueba->proximo_udp);
      }
    }
  }
  return plazo;
}
}
