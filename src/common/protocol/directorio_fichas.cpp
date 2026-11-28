#include "common/protocol/directorio_fichas.h"

#include <algorithm>

namespace ventrik::protocolo {

namespace {

constexpr std::uint8_t kCaminoDirecto = 1;
constexpr std::uint8_t kCaminoPorRelay = 2;
constexpr std::uint16_t kPuertoMinimoFicha = 1024;

bool es_ms_al_relay_valido(std::uint16_t ms, bool por_relay) {
  return por_relay ? ms <= kMaximoMsAlRelay || ms == kSinMedir : ms == kSinMedir;
}

bool es_forma_ficha_anotada_valida(const FichaAnotada& ficha) {
  if (ficha.relay.has_value()) return ficha.puerto == 0 && es_ms_al_relay_valido(ficha.ms_al_relay, true);
  return ficha.puerto >= kPuertoMinimoFicha && es_ms_al_relay_valido(ficha.ms_al_relay, false);
}

bool es_forma_ficha_publica_valida(const FichaPublica& ficha) {
  if (ficha.directo.has_value() == ficha.relay.has_value()) return false;
  if (ficha.directo.has_value()) return ficha.directo->puerto >= kPuertoMinimoFicha && ficha.ms_al_relay == kSinMedir;
  return es_ms_al_relay_valido(ficha.ms_al_relay, true);
}

bool es_camino_de_relay_aceptable(const Camino& camino, const ReglasDeEnlace& reglas) {
  return camino.tipo == TipoDeCamino::nombre ? camino.direccion.puerto >= kPuertoMinimoFicha
                                             : es_direccion_aceptable(camino.direccion, reglas);
}

void escribir_relay_de_ficha(Escritor& escritor, const RelayDeFicha& relay, std::uint16_t ms_al_relay) {
  escribir_camino(escritor, relay.camino);
  escritor.escribir_bytes(relay.huella);
  escritor.escribir_u16(ms_al_relay);
}

void leer_relay_de_ficha(Lector& lector, RelayDeFicha& relay, std::uint16_t& ms_al_relay) {
  leer_camino(lector, relay.camino);
  const auto huella = lector.leer_bytes(cifrado::Huella::kBytes);
  if (huella.size() != cifrado::Huella::kBytes) {
    lector.marcar_error();
  } else {
    std::copy(huella.begin(), huella.end(), relay.huella.begin());
  }
  ms_al_relay = lector.leer_u16();
  if (!es_ms_al_relay_valido(ms_al_relay, true)) lector.marcar_error();
}

}

bool es_ficha_anotada_aceptable(const FichaAnotada& ficha, const ReglasDeEnlace& reglas) {
  if (!es_forma_ficha_anotada_valida(ficha) || !es_ficha_valida(ficha.ficha)) {
    return false;
  }
  if (ficha.relay.has_value()) {
    return es_camino_de_relay_aceptable(ficha.relay->camino, reglas);
  }
  return true;
}

bool es_ficha_publica_aceptable(const FichaPublica& ficha, const ReglasDeEnlace& reglas) {
  if (!es_forma_ficha_publica_valida(ficha) || !es_ficha_valida(ficha.ficha)) {
    return false;
  }
  if (ficha.directo.has_value()) {
    return es_direccion_aceptable(*ficha.directo, reglas);
  }
  return es_camino_de_relay_aceptable(ficha.relay->camino, reglas);
}

void escribir_ficha_anotada(Escritor& escritor, const FichaAnotada& ficha) {
  if (!es_forma_ficha_anotada_valida(ficha)) {
    escritor.marcar_error();
    return;
  }
  escribir_ficha(escritor, ficha.ficha);
  if (ficha.relay.has_value()) {
    escritor.escribir_u8(kCaminoPorRelay);
    escribir_relay_de_ficha(escritor, *ficha.relay, ficha.ms_al_relay);
  } else {
    escritor.escribir_u8(kCaminoDirecto);
    escritor.escribir_u16(ficha.puerto);
  }
}

void leer_ficha_anotada(Lector& lector, FichaAnotada& ficha) {
  ficha = FichaAnotada{};
  leer_ficha(lector, ficha.ficha);
  const std::uint8_t camino = lector.leer_u8();
  if (camino == kCaminoDirecto) {
    ficha.puerto = lector.leer_u16();
    if (ficha.puerto < kPuertoMinimoFicha) lector.marcar_error();
    ficha.relay.reset();
    ficha.ms_al_relay = kSinMedir;
  } else if (camino == kCaminoPorRelay) {
    ficha.puerto = 0;
    ficha.relay = RelayDeFicha{};
    leer_relay_de_ficha(lector, *ficha.relay, ficha.ms_al_relay);
  } else {
    lector.marcar_error();
  }
}

void escribir_ficha_publica(Escritor& escritor, const FichaPublica& ficha) {
  if (!es_forma_ficha_publica_valida(ficha)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_bytes(ficha.huella);
  escritor.escribir_u16(ficha.version_de_protocolo);
  escribir_ficha(escritor, ficha.ficha);
  if (ficha.directo.has_value()) {
    escritor.escribir_u8(kCaminoDirecto);
    escribir_direccion(escritor, *ficha.directo);
  } else {
    escritor.escribir_u8(kCaminoPorRelay);
    escribir_relay_de_ficha(escritor, *ficha.relay, ficha.ms_al_relay);
  }
}

void leer_ficha_publica(Lector& lector, FichaPublica& ficha) {
  ficha = FichaPublica{};
  const auto huella = lector.leer_bytes(cifrado::Huella::kBytes);
  if (huella.size() != cifrado::Huella::kBytes) {
    lector.marcar_error();
  } else {
    std::copy(huella.begin(), huella.end(), ficha.huella.begin());
  }
  ficha.version_de_protocolo = lector.leer_u16();
  leer_ficha(lector, ficha.ficha);
  const std::uint8_t camino = lector.leer_u8();
  if (camino == kCaminoDirecto) {
    ficha.directo.emplace();
    leer_direccion(lector, *ficha.directo);
    if (ficha.directo->puerto < kPuertoMinimoFicha) lector.marcar_error();
    ficha.relay.reset();
    ficha.ms_al_relay = kSinMedir;
  } else if (camino == kCaminoPorRelay) {
    ficha.directo.reset();
    ficha.relay = RelayDeFicha{};
    leer_relay_de_ficha(lector, *ficha.relay, ficha.ms_al_relay);
  } else {
    lector.marcar_error();
  }
}

}
