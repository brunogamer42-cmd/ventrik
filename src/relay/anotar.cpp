#include "relay/servidores.h"
#include "common/cifrado/clave.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/secreto.h"

#include <algorithm>

namespace ventrik::relay {

Desafio::~Desafio() {
  cifrado::borrar(bytes);
}

std::optional<Desafio> nuevo_desafio(std::size_t ocupados, const OpcionesRelay& opciones, Instante ahora) {
  Desafio desafio;
  if (ocupados >= opciones.muy_lleno) {
    desafio.dificultad = static_cast<std::uint8_t>(opciones.dificultad_alta);
  } else if (ocupados >= opciones.casi_lleno) {
    desafio.dificultad = static_cast<std::uint8_t>(opciones.dificultad);
  }
  if (cifrado::aleatorio(nullptr, desafio.bytes.data(), desafio.bytes.size()) != 0) {
    return std::nullopt;
  }
  desafio.vence = ahora + opciones.plazo_para_anotarse;
  return desafio;
}

std::optional<protocolo::MotivoRelay> revisar_anotar(const protocolo::RelayAnotar& pedido, const Desafio& desafio,
                                                     const cifrado::Huella::Bytes& huella_relay, Instante ahora,
                                                     cifrado::Huella::Bytes& huella) {
  if (ahora >= desafio.vence) {
    return protocolo::MotivoRelay::firma_invalida;
  }
  const auto publica = cifrado::huella_de_publica(pedido.clave);
  if (!publica.has_value()) {
    return protocolo::MotivoRelay::firma_invalida;
  }
  if (!cifrado::verificar_firma(pedido.clave, protocolo::lo_que_firma_el_servidor(huella_relay, desafio.bytes),
                                pedido.firma)) {
    return protocolo::MotivoRelay::firma_invalida;
  }
  if (!protocolo::prueba_de_trabajo_valida(desafio.bytes, publica->bytes(), pedido.prueba_de_trabajo,
                                           desafio.dificultad)) {
    return protocolo::MotivoRelay::prueba_de_trabajo;
  }
  huella = publica->bytes();
  return std::nullopt;
}

std::optional<std::size_t> TablaDeServidores::lugar_para_ceder(Instante ahora) const {
  std::optional<std::size_t> mejor;
  Instante mejor_marca{};
  for (std::size_t i = 0; i < servidores_.size(); ++i) {
    const ServidorAnotado& servidor = *servidores_[i];
    if (servidor.admitidas != 0) {
      continue;
    }
    const Instante marca = std::max(servidor.anotado, servidor.ultima_gente);
    if (ahora - marca < opciones_.cesion_tras) {
      continue;
    }
    if (!mejor.has_value() || marca < mejor_marca) {
      mejor = i;
      mejor_marca = marca;
    }
  }
  return mejor;
}

}
