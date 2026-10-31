#include "common/protocol/transferencias.h"

#include <algorithm>
#include <initializer_list>

namespace ventrik::protocolo {
namespace {
template <std::size_t N>
void leer_fijos(Lector& lector, std::array<std::uint8_t, N>& destino) {
  const auto bytes = lector.leer_bytes(N);
  std::copy(bytes.begin(), bytes.end(), destino.begin());
}

bool es_desde_valido(std::uint64_t desde) { return desde % kBytesPedazo == 0 && desde <= kMaximoTamanoArchivo; }

bool es_valido(const ConexionDeArchivos& mensaje) {
  return mensaje.pedazos_en_vuelo >= 1 && mensaje.pedazos_en_vuelo <= kMaximoPedazosEnVuelo;
}

bool es_valido(const Subir& mensaje) {
  return es_nombre_de_adjunto_valido(mensaje.nombre) && es_tamano_de_archivo_valido(mensaje.tamano);
}

bool es_valido(const SubidaAceptada& mensaje) { return es_desde_valido(mensaje.desde); }

bool es_valido(const Pedazo& mensaje) {
  return es_desde_valido(mensaje.desde) && !mensaje.datos.empty() && mensaje.datos.size() <= kBytesPedazo &&
         mensaje.desde + mensaje.datos.size() <= kMaximoTamanoArchivo;
}

bool es_valido(const RecibidoHasta& mensaje) { return mensaje.hasta <= kMaximoTamanoArchivo; }

bool es_valido(const Bajar& mensaje) { return es_desde_valido(mensaje.desde); }

bool es_valido(const BajadaAceptada& mensaje) {
  return es_tamano_de_archivo_valido(mensaje.tamano) && es_desde_valido(mensaje.desde) &&
         mensaje.desde <= mensaje.tamano;
}

bool es_valido(const Rechazada& mensaje) {
  return static_cast<std::uint8_t>(mensaje.motivo) >= 1 && mensaje.motivo <= kUltimoMotivoNegado;
}

bool es_valido(const PedirBaseDeVirus& mensaje) { return mensaje.cual <= kUltimaBaseDeVirus; }

template <typename Mensaje>
bool escribible(Escritor& escritor, const Mensaje& mensaje) {
  if (!es_valido(mensaje)) {
    escritor.marcar_error();
    return false;
  }
  return true;
}

template <typename Mensaje>
void validar(Lector& lector, const Mensaje& mensaje) {
  if (lector.ok() && !es_valido(mensaje)) {
    lector.marcar_error();
  }
}

bool es_uno_de(std::uint16_t tipo, std::initializer_list<TipoMensaje> tipos) {
  return std::any_of(tipos.begin(), tipos.end(),
                     [tipo](TipoMensaje uno) { return tipo == static_cast<std::uint16_t>(uno); });
}

}

bool es_de_archivos_del_programa(std::uint16_t tipo) {
  return es_uno_de(tipo, {TipoMensaje::subir, TipoMensaje::pedazo, TipoMensaje::recibido_hasta, TipoMensaje::bajar,
                          TipoMensaje::cancelar, TipoMensaje::pedir_base_de_virus});
}

bool es_de_archivos_del_servidor(std::uint16_t tipo) {
  return es_uno_de(tipo, {TipoMensaje::conexion_de_archivos, TipoMensaje::subida_aceptada, TipoMensaje::pedazo,
                          TipoMensaje::recibido_hasta, TipoMensaje::bajada_aceptada, TipoMensaje::rechazada,
                          TipoMensaje::terminada});
}

void escribir(Escritor& escritor, const AbrirConPase& mensaje) { escritor.escribir_bytes(mensaje.pase); }

void leer(Lector& lector, AbrirConPase& mensaje) { leer_fijos(lector, mensaje.pase); }

void escribir(Escritor& escritor, const ConexionDeArchivos& mensaje) {
  if (escribible(escritor, mensaje)) {
    escritor.escribir_u8(mensaje.pedazos_en_vuelo);
  }
}

void leer(Lector& lector, ConexionDeArchivos& mensaje) {
  mensaje.pedazos_en_vuelo = lector.leer_u8();
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const Subir& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_u32(mensaje.canal);
  escritor.escribir_texto(mensaje.nombre, kMaximoBytesNombreArchivo);
  escritor.escribir_u64(mensaje.tamano);
  escritor.escribir_bytes(mensaje.huella);
  escritor.escribir_booleano(mensaje.con_contrasena);
  escritor.escribir_booleano(mensaje.retomar.has_value());
  if (mensaje.retomar) {
    escritor.escribir_bytes(*mensaje.retomar);
  }
}

void leer(Lector& lector, Subir& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  mensaje.canal = lector.leer_u32();
  mensaje.nombre = lector.leer_texto(kMaximoBytesNombreArchivo);
  mensaje.tamano = lector.leer_u64();
  leer_fijos(lector, mensaje.huella);
  mensaje.con_contrasena = lector.leer_booleano();
  mensaje.retomar.reset();
  if (lector.leer_booleano()) {
    leer_fijos(lector, mensaje.retomar.emplace());
  }
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const SubidaAceptada& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_bytes(mensaje.numero);
  escritor.escribir_u64(mensaje.desde);
}

void leer(Lector& lector, SubidaAceptada& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  leer_fijos(lector, mensaje.numero);
  mensaje.desde = lector.leer_u64();
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const Pedazo& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_u64(mensaje.desde);
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.datos.size()));
  escritor.escribir_bytes(mensaje.datos);
}

void leer(Lector& lector, Pedazo& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  mensaje.desde = lector.leer_u64();
  const std::size_t largo = lector.leer_u16();
  if (largo == 0 || largo > kBytesPedazo) {
    lector.marcar_error();
    return;
  }
  const auto bytes = lector.leer_bytes(largo);
  mensaje.datos.assign(bytes.begin(), bytes.end());
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const RecibidoHasta& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_u64(mensaje.hasta);
}

void leer(Lector& lector, RecibidoHasta& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  mensaje.hasta = lector.leer_u64();
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const Bajar& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_bytes(mensaje.archivo);
  escritor.escribir_u64(mensaje.desde);
}

void leer(Lector& lector, Bajar& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  leer_fijos(lector, mensaje.archivo);
  mensaje.desde = lector.leer_u64();
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const BajadaAceptada& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_u64(mensaje.tamano);
  escritor.escribir_bytes(mensaje.huella);
  escritor.escribir_u64(mensaje.desde);
}

void leer(Lector& lector, BajadaAceptada& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  mensaje.tamano = lector.leer_u64();
  leer_fijos(lector, mensaje.huella);
  mensaje.desde = lector.leer_u64();
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const Cancelar& mensaje) { escritor.escribir_u32(mensaje.transferencia); }

void leer(Lector& lector, Cancelar& mensaje) { mensaje.transferencia = lector.leer_u32(); }

void escribir(Escritor& escritor, const Rechazada& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.motivo));
}

void leer(Lector& lector, Rechazada& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  mensaje.motivo = static_cast<MotivoNegado>(lector.leer_u8());
  validar(lector, mensaje);
}

void escribir(Escritor& escritor, const Terminada& mensaje) {
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_bytes(mensaje.archivo);
}

void leer(Lector& lector, Terminada& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  leer_fijos(lector, mensaje.archivo);
}

void escribir(Escritor& escritor, const PedirBaseDeVirus& mensaje) {
  if (!escribible(escritor, mensaje)) {
    return;
  }
  escritor.escribir_u32(mensaje.transferencia);
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.cual));
  escritor.escribir_u32(mensaje.version_que_tengo);
}

void leer(Lector& lector, PedirBaseDeVirus& mensaje) {
  mensaje.transferencia = lector.leer_u32();
  mensaje.cual = static_cast<BaseDeVirus>(lector.leer_u8());
  mensaje.version_que_tengo = lector.leer_u32();
  validar(lector, mensaje);
}

}
