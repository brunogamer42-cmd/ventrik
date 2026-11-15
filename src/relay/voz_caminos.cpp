#include "relay/voz.h"
#include "relay/filtros.h"
#include "common/cifrado/huella.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/secreto.h"
#include <algorithm>
#include <iterator>
namespace ventrik::relay {
namespace {
bool iguales(const std::array<std::uint8_t, 32>& a, const std::array<std::uint8_t, 32>& b) {
  return cifrado::Huella(a) == cifrado::Huella(b);
}
}
void VozDelRelay::servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo) {
  if (Camino* existente = camino(servidor); existente != nullptr) {
    existente->testigo = testigo;
    existente->candidato.reset();
    existente->esperando_eco = false;
    return;
  }
  auto nuevo = std::make_unique<Camino>();
  nuevo->servidor = servidor;
  nuevo->testigo = testigo;
  caminos_.push_back(std::move(nuevo));
}
void VozDelRelay::servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo,
                                 const red::Direccion& ip) {
  servidor_nuevo(servidor, testigo);
  Camino* camino_servidor = camino(servidor);
  if (camino_servidor->confirmado.has_value() && bloque_de(*camino_servidor->confirmado, 64) != bloque_de(ip, 64)) {
    camino_servidor->confirmado.reset();
  }
  camino_servidor->ip = ip;
}
void VozDelRelay::servidor_fuera(std::uint32_t servidor) {
  caminos_.erase(std::remove_if(caminos_.begin(), caminos_.end(), [servidor](const std::unique_ptr<Camino>& e) {
                  return e->servidor == servidor;
                }),
                caminos_.end());
  for (auto it = numeros_.begin(); it != numeros_.end();) {
    if (it->second.servidor == servidor)
      it = numeros_.erase(it);
    else
      ++it;
  }
}
std::optional<red::Direccion> VozDelRelay::camino_de(std::uint32_t servidor) const {
  for (const auto& c : caminos_) {
    if (c->servidor == servidor)
      return c->confirmado;
  }
  return std::nullopt;
}
void VozDelRelay::vencer(Instante ahora) {
  for (auto& c : caminos_) {
    if (c->confirmado.has_value() && ahora - c->ultimo >= kVenceCamino) {
      c->confirmado.reset();
      c->candidato.reset();
    }
  }
  for (auto it = numeros_.begin(); it != numeros_.end();) {
    if (ahora - it->second.ultimo >= kVenceNumero)
      it = numeros_.erase(it);
    else
      ++it;
  }
}
Reenvio VozDelRelay::control(const red::Direccion& origen, const protocolo::ControlUdp& control, Instante ahora) {
  if (control.tipo == protocolo::TipoDeControlUdp::testigo) {
    Camino* encontrado = nullptr;
    for (auto& c : caminos_) {
      if (iguales(c->testigo, control.valor))
        encontrado = c.get();
    }
    if (encontrado == nullptr)
      return Reenvio{};
    if (encontrado->ip.has_value() && bloque_de(origen, 64) != bloque_de(*encontrado->ip, 64))
      return Reenvio{};
    encontrado->candidato = origen;
    if (encontrado->esperando_eco && ahora - encontrado->ida_en < kEntreIdas)
      return Reenvio{};
    if (cifrado::aleatorio(nullptr, encontrado->ida.data(), encontrado->ida.size()) != 0)
      return Reenvio{};
    encontrado->ida_en = ahora;
    encontrado->esperando_eco = true;
    respuesta_.fill(0);
    respuesta_[8] = static_cast<std::uint8_t>(protocolo::TipoDeControlUdp::ida_y_vuelta);
    std::copy(encontrado->ida.begin(), encontrado->ida.end(), respuesta_.begin() + 9);
    return Reenvio{origen, gsl::span<const std::uint8_t>(respuesta_), encontrado->servidor, false};
  }
  if (control.tipo == protocolo::TipoDeControlUdp::eco) {
    for (auto& c : caminos_) {
      if (c->esperando_eco && ahora - c->ida_en < kEsperaDeEco && c->candidato.has_value() && *c->candidato == origen &&
          iguales(c->ida, control.valor)) {
        c->confirmado = origen;
        c->ultimo = ahora;
        c->esperando_eco = false;
        cifrado::borrar(c->ida);
        break;
      }
    }
    return Reenvio{};
  }
  if (control.tipo == protocolo::TipoDeControlUdp::aviso) {
    for (auto& c : caminos_) {
      if (c->confirmado.has_value() && *c->confirmado == origen) {
        c->ultimo = ahora;
        break;
      }
    }
    return Reenvio{};
  }
  return Reenvio{};
}
Reenvio VozDelRelay::recibir(const red::Direccion& origen, gsl::span<const std::uint8_t> datagrama, Instante ahora) {
  if (datagrama.size() >= 8 &&
      std::all_of(datagrama.begin(), datagrama.begin() + 8, [](std::uint8_t v) { return v == 0; })) {
    if (auto leido = protocolo::leer_control_udp(datagrama); leido.has_value())
      return control(origen, *leido, ahora);
    return Reenvio{};
  }
  auto separado = protocolo::separar_numero(datagrama);
  if (!separado.has_value())
    return Reenvio{};
  auto numero = numeros_.find(separado->numero);
  Camino* ese_camino = nullptr;
  for (auto& c : caminos_) {
    if (c->confirmado.has_value() && *c->confirmado == origen) {
      ese_camino = c.get();
      break;
    }
  }
  if (ese_camino != nullptr) {
    if (numero == numeros_.end() || numero->second.servidor != ese_camino->servidor)
      return Reenvio{};
    return de_servidor(*ese_camino, numero->second, datagrama, ahora);
  }
  if (numero == numeros_.end())
    return Reenvio{};
  return de_persona(numero->second, origen, datagrama, ahora);
}
}
