#include "common/protocol/directorio_mensajes.h"
#include <algorithm>

namespace ventrik::protocolo {
namespace {
template <typename T>
void leer_fijos(Lector& lector, T& destino) {
  const std::size_t cantidad = destino.size();
  const auto bytes = lector.leer_bytes(cantidad);
  if (!lector.ok() || static_cast<std::size_t>(bytes.size()) != cantidad) {
    lector.marcar_error();
    return;
  }
  std::copy(bytes.begin(), bytes.end(), destino.begin());
}

bool firma_valida(const std::vector<std::uint8_t>& firma) {
  return firma.size() >= static_cast<std::size_t>(8) && firma.size() <= static_cast<std::size_t>(kMaximoFirma);
}
}

std::vector<std::uint8_t> lo_que_se_firma(std::string_view etiqueta, const cifrado::Huella::Bytes& huella,
                                          gsl::span<const std::uint8_t> desafio) {
  if (desafio.size() != static_cast<std::size_t>(32)) return {};
  std::vector<std::uint8_t> resultado;
  resultado.insert(resultado.end(), etiqueta.begin(), etiqueta.end());
  resultado.insert(resultado.end(), huella.begin(), huella.end());
  resultado.insert(resultado.end(), desafio.begin(), desafio.end());
  return resultado;
}

bool permitido_en_directorio(TipoMensaje tipo, LadoDeDirectorio quien_manda) {
  switch (quien_manda) {
    case LadoDeDirectorio::directorio:
      switch (tipo) {
        case TipoMensaje::bienvenida: case TipoMensaje::rechazo: case TipoMensaje::ping:
        case TipoMensaje::pong: case TipoMensaje::relay_desafio: case TipoMensaje::directorio_anotado:
        case TipoMensaje::directorio_parte_de_lista: case TipoMensaje::directorio_sin_cambios:
        case TipoMensaje::directorio_reporte_recibido: case TipoMensaje::directorio_estado_de_reportes:
        case TipoMensaje::directorio_negado: case TipoMensaje::relay_numero_de_prueba:
        case TipoMensaje::relay_resultado_de_prueba: return true;
        default: return false;
      }
    case LadoDeDirectorio::cliente:
      switch (tipo) {
        case TipoMensaje::hola: case TipoMensaje::ping: case TipoMensaje::pong:
        case TipoMensaje::directorio_anotar: case TipoMensaje::directorio_baja:
        case TipoMensaje::directorio_pedir_lista: case TipoMensaje::directorio_mandar_reporte:
        case TipoMensaje::directorio_consultar_reportes: case TipoMensaje::relay_pedir_prueba:
        case TipoMensaje::relay_probar: return true;
        default: return false;
      }
    default: return false;
  }
}

void escribir(Escritor& escritor, const DirectorioAnotar& mensaje) {
  if (mensaje.clave[0] != 0x04 || !firma_valida(mensaje.firma)) { escritor.marcar_error(); return; }
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.clave));
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.firma.size()));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.firma));
  escritor.escribir_u64(mensaje.prueba_de_trabajo);
  escribir_ficha_anotada(escritor, mensaje.ficha);
}

void leer(Lector& lector, DirectorioAnotar& mensaje) {
  leer_fijos(lector, mensaje.clave);
  if (!lector.ok() || mensaje.clave[0] != 0x04) { lector.marcar_error(); return; }
  const std::size_t largo = static_cast<std::size_t>(lector.leer_u16());
  if (largo < static_cast<std::size_t>(8) || largo > static_cast<std::size_t>(kMaximoFirma)) { lector.marcar_error(); return; }
  const auto firma = lector.leer_bytes(largo);
  if (!lector.ok() || static_cast<std::size_t>(firma.size()) != largo) { lector.marcar_error(); return; }
  mensaje.firma.assign(firma.begin(), firma.end());
  mensaje.prueba_de_trabajo = lector.leer_u64();
  if (!lector.ok()) return;
  leer_ficha_anotada(lector, mensaje.ficha);
}

void escribir(Escritor& escritor, const DirectorioAnotado& mensaje) {
  const std::uint8_t estado = static_cast<std::uint8_t>(mensaje.estado);
  if (estado < 1 || estado > 3 || mensaje.segundos_para_renovar < kMinimoSegundosRenovar ||
      mensaje.segundos_para_renovar > kMaximoSegundosRenovar ||
      (mensaje.ip_publica.has_value() && !es_direccion_aceptable(*mensaje.ip_publica, ReglasDeEnlace{}))) {
    escritor.marcar_error(); return;
  }
  escritor.escribir_u8(estado);
  escritor.escribir_u16(mensaje.segundos_para_renovar);
  escritor.escribir_booleano(mensaje.ip_publica.has_value());
  if (mensaje.ip_publica.has_value()) escribir_direccion(escritor, *mensaje.ip_publica);
}

void leer(Lector& lector, DirectorioAnotado& mensaje) {
  const std::uint8_t estado = lector.leer_u8();
  if (estado < 1 || estado > 3) { lector.marcar_error(); return; }
  mensaje.estado = static_cast<EstadoDeAnotacion>(estado);
  mensaje.segundos_para_renovar = lector.leer_u16();
  if (mensaje.segundos_para_renovar < kMinimoSegundosRenovar || mensaje.segundos_para_renovar > kMaximoSegundosRenovar) {
    lector.marcar_error(); return;
  }
  const bool con_ip = lector.leer_booleano();
  if (!lector.ok()) return;
  if (!con_ip) { mensaje.ip_publica.reset(); return; }
  red::Direccion direccion;
  leer_direccion(lector, direccion);
  if (!lector.ok()) return;
  if (!es_direccion_aceptable(direccion, ReglasDeEnlace{})) { lector.marcar_error(); return; }
  mensaje.ip_publica = direccion;
}

void escribir(Escritor& escritor, const DirectorioBaja& mensaje) {
  if (mensaje.clave[0] != 0x04 || !firma_valida(mensaje.firma)) { escritor.marcar_error(); return; }
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.clave));
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.firma.size()));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.firma));
}

void leer(Lector& lector, DirectorioBaja& mensaje) {
  leer_fijos(lector, mensaje.clave);
  if (!lector.ok() || mensaje.clave[0] != 0x04) { lector.marcar_error(); return; }
  const std::size_t largo = static_cast<std::size_t>(lector.leer_u16());
  if (largo < static_cast<std::size_t>(8) || largo > static_cast<std::size_t>(kMaximoFirma)) { lector.marcar_error(); return; }
  const auto firma = lector.leer_bytes(largo);
  if (!lector.ok() || static_cast<std::size_t>(firma.size()) != largo) { lector.marcar_error(); return; }
  mensaje.firma.assign(firma.begin(), firma.end());
}

void escribir(Escritor& escritor, const DirectorioNegado& mensaje) {
  const std::uint8_t motivo = static_cast<std::uint8_t>(mensaje.motivo);
  if ((!permitido_en_directorio(mensaje.pedido, LadoDeDirectorio::cliente) && mensaje.pedido != TipoMensaje::nodo_hola) || motivo < 1 ||
      motivo > kUltimoMotivoDirectorio || mensaje.segundos_de_espera > kMaximoSegundosDeEspera) {
    escritor.marcar_error(); return;
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.pedido));
  escritor.escribir_u8(motivo);
  escritor.escribir_u32(mensaje.segundos_de_espera);
}

void leer(Lector& lector, DirectorioNegado& mensaje) {
  mensaje.pedido = static_cast<TipoMensaje>(lector.leer_u16());
  const std::uint8_t motivo = lector.leer_u8();
  mensaje.segundos_de_espera = lector.leer_u32();
  if ((!permitido_en_directorio(mensaje.pedido, LadoDeDirectorio::cliente) && mensaje.pedido != TipoMensaje::nodo_hola) || motivo < 1 ||
      motivo > kUltimoMotivoDirectorio || mensaje.segundos_de_espera > kMaximoSegundosDeEspera) {
    lector.marcar_error(); return;
  }
  mensaje.motivo = static_cast<MotivoDirectorio>(motivo);
}
}
