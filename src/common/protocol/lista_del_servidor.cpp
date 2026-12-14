#include "common/protocol/lista_del_servidor.h"

#include <algorithm>
#include <variant>

namespace ventrik::protocolo {

void escribir(Escritor&, const PedirConfigDeLista&) {}

void leer(Lector&, PedirConfigDeLista&) {}

void escribir(Escritor& escritor, const CambiarConfigDeLista& mensaje) {
  escribir_config_de_lista(escritor, mensaje.config);
}

void leer(Lector& lector, CambiarConfigDeLista& mensaje) {
  leer_config_de_lista(lector, mensaje.config);
  if (lector.ok() && !es_config_de_lista_valida(mensaje.config)) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const ConfigDeListaDelServidor& mensaje) {
  escribir_config_de_lista(escritor, mensaje.config);
  if (mensaje.estados.size() > kMaximoEstadosDeLista) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.estados.size()));
  for (const auto& estado : mensaje.estados) {
    escritor.escribir_bytes(estado.huella);
    escritor.escribir_u8(static_cast<std::uint8_t>(estado.estado));
    const std::uint8_t motivo = static_cast<std::uint8_t>(
        estado.motivo ? static_cast<std::uint8_t>(*estado.motivo) : 0);
    escritor.escribir_u8(motivo);
    escritor.escribir_u32(estado.segundos);
  }
}

void leer(Lector& lector, ConfigDeListaDelServidor& mensaje) {
  leer_config_de_lista(lector, mensaje.config);
  if (!lector.ok()) {
    return;
  }
  const std::uint8_t cantidad = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  if (static_cast<std::size_t>(cantidad) > kMaximoEstadosDeLista) {
    lector.marcar_error();
    return;
  }
  mensaje.estados.clear();
  const std::size_t total = cantidad;
  for (std::size_t i = 0; i < total; ++i) {
    const auto huella = lector.leer_bytes(cifrado::Huella::kBytes);
    if (huella.size() != cifrado::Huella::kBytes) {
      lector.marcar_error();
      return;
    }
    EstadoEnDirectorio estado;
    std::copy(huella.begin(), huella.end(), estado.huella.begin());
    const std::uint8_t valor_estado = lector.leer_u8();
    if (!lector.ok() || valor_estado < 1 || valor_estado > kUltimoEstadoDeLista) {
      lector.marcar_error();
      return;
    }
    estado.estado = static_cast<EstadoDeLista>(valor_estado);
    const std::uint8_t valor_motivo = lector.leer_u8();
    if (!lector.ok() || valor_motivo > kUltimoMotivoDirectorio) {
      lector.marcar_error();
      return;
    }
    if (valor_motivo != 0) {
      estado.motivo = static_cast<MotivoDirectorio>(valor_motivo);
    }
    estado.segundos = lector.leer_u32();
    if (!lector.ok()) {
      return;
    }
    mensaje.estados.push_back(estado);
  }
}

namespace {
bool oficial_oculto = false;
}

void ocultar_directorio_oficial() { oficial_oculto = true; }

std::optional<RelayConocido> directorio_oficial() {
  if (oficial_oculto || std::string_view(kEnlaceDirectorioOficial).empty()) {
    return std::nullopt;
  }
  const auto enlace = leer_enlace(kEnlaceDirectorioOficial, ReglasDeEnlace{});
  if (!enlace) {
    return std::nullopt;
  }
  const auto* de_directorio = std::get_if<EnlaceDeDirectorio>(&*enlace);
  if (de_directorio == nullptr) {
    return std::nullopt;
  }
  RelayConocido relay;
  relay.camino = de_directorio->camino;
  relay.huella = de_directorio->huella;
  if (relay.camino.tipo == TipoDeCamino::nombre &&
      relay.camino.nombre.size() <= kMaximoBytesNombreRelay) {
    relay.nombre = relay.camino.nombre;
  }
  return relay;
}

}
