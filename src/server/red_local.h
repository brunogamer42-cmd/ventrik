#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <gsl/gsl>
#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

constexpr int kDatagramasRedLocalPorVuelta = 32;
constexpr double kRafagaRedLocal = 20;
constexpr double kRedLocalPorSegundo = 10;

struct DatosParaRedLocal {
  cifrado::Huella::Bytes huella{};
  std::uint16_t puerto = 0;
  std::uint16_t personas = 0;
  std::uint16_t tope = 0;
  bool con_contrasena = false;
  bool solo_con_invitacion = false;
  std::string nombre;
};

inline std::optional<protocolo::PreguntaRedLocal> pregunta_de_red_local(gsl::span<const std::uint8_t> datos, const red::Direccion& origen) {
  if (origen.puerto == 0 || !red::es_de_red_local(origen)) {
    return std::nullopt;
  }
  return protocolo::leer_pregunta(datos);
}

inline std::vector<std::uint8_t> respuesta_de_red_local(const protocolo::PreguntaRedLocal& pregunta, const DatosParaRedLocal& propios) {
  protocolo::RespuestaRedLocal respuesta;
  respuesta.numero = pregunta.numero;
  respuesta.huella = propios.huella;
  respuesta.puerto = propios.puerto;
  respuesta.personas = propios.personas;
  respuesta.tope = propios.tope;
  respuesta.con_contrasena = propios.con_contrasena;
  respuesta.solo_con_invitacion = propios.solo_con_invitacion;
  respuesta.nombre = propios.nombre;
  auto armada = protocolo::armar_respuesta(respuesta);
  if (armada.size() > protocolo::kBytesPreguntaRedLocal) {
    return {};
  }
  return armada;
}

class AnuncioEnRedLocal {
 public:
  bool abrir(const protocolo::ConfigDeRed& config, const red::Direccion& donde = red::Direccion{0, red::kPuertoRedLocal}) {
    cerrar();
    if (!config.aparecer_en_red_local) {
      return false;
    }
    socket_ = red::abrir_udp_compartido(donde);
    return socket_.valido();
  }

  const red::Socket* socket() const {
    if (socket_.valido()) {
      return &socket_;
    }
    return nullptr;
  }

  std::uint16_t puerto() const {
    if (socket_.valido()) {
      const auto local = red::direccion_local(socket_);
      if (local) {
        return local->puerto;
      }
    }
    return 0;
  }

  void atender(const std::function<DatosParaRedLocal()>& dar_datos, Instante ahora) {
    if (!socket_.valido()) {
      return;
    }
    std::optional<DatosParaRedLocal> datos;
    std::array<std::uint8_t, protocolo::kBytesPreguntaRedLocal + 1> lectura{};
    for (int i = 0; i < kDatagramasRedLocalPorVuelta; ++i) {
      const auto recibido = red::recibir_de(socket_, lectura);
      if (!recibido) {
        return;
      }
      const auto pregunta = pregunta_de_red_local(gsl::span<const std::uint8_t>(lectura.data(), recibido->largo), recibido->origen);
      if (!pregunta) {
        continue;
      }
      if (!tope_.tomar(ahora)) {
        continue;
      }
      if (!datos) {
        datos = dar_datos();
      }
      const auto respuesta = respuesta_de_red_local(*pregunta, *datos);
      if (!respuesta.empty()) {
        red::enviar_a(socket_, recibido->origen, respuesta);
      }
    }
  }

  void atender(const DatosParaRedLocal& datos, Instante ahora) {
    atender([&datos] { return datos; }, ahora);
  }

  void cerrar() {
    socket_ = red::Socket();
  }

 private:
  red::Socket socket_;
  Cubeta tope_{kRafagaRedLocal, kRedLocalPorSegundo};
};

}
