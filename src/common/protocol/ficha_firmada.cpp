#include "common/protocol/ficha_firmada.h"

#include <algorithm>
#include <utility>

namespace ventrik::protocolo {

std::vector<std::uint8_t> lo_que_firma_la_ficha(const FichaFirmada& ficha) {
  Escritor escritor;
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t*>(kEtiquetaFichaFirmada), sizeof(kEtiquetaFichaFirmada) - 1));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(ficha.clave.data(), ficha.clave.size()));
  escritor.escribir_u64(ficha.fecha);
  escribir_ficha_publica(escritor, ficha.publica);
  if (!escritor.ok()) {
    return {};
  }
  return std::move(escritor).soltar();
}

std::optional<FichaFirmada> firmar_ficha(const FichaPublica& publica, const cifrado::Clave& clave, std::uint64_t fecha) {
  FichaFirmada ficha;
  ficha.clave = clave.publica();
  ficha.fecha = fecha;
  ficha.publica = publica;
  ficha.publica.huella = clave.huella().bytes();
  const std::vector<std::uint8_t> datos = lo_que_firma_la_ficha(ficha);
  if (datos.empty()) {
    return std::nullopt;
  }
  const std::optional<std::vector<std::uint8_t>> firma =
      clave.firmar(gsl::span<const std::uint8_t>(datos.data(), datos.size()));
  if (!firma.has_value()) {
    return std::nullopt;
  }
  ficha.firma = *firma;
  return ficha;
}

bool es_ficha_firmada_valida(const FichaFirmada& ficha, std::uint64_t ahora) {
  const std::optional<cifrado::Huella> huella = cifrado::huella_de_publica(ficha.clave);
  if (!huella.has_value()) {
    return false;
  }
  if (!(*huella == cifrado::Huella(ficha.publica.huella))) {
    return false;
  }
  if (ficha.fecha > ahora && ficha.fecha - ahora > kMargenDeRelojDeFicha) {
    return false;
  }
  if (ahora > ficha.fecha && ahora - ficha.fecha > kSegundosDeVidaDeFicha + kMargenDeRelojDeFicha) {
    return false;
  }
  if (!es_ficha_publica_aceptable(ficha.publica, ReglasDeEnlace{})) {
    return false;
  }
  if (ficha.firma.size() < kMinimoFirmaDeFicha || ficha.firma.size() > cifrado::kMaximoFirma) {
    return false;
  }
  const std::vector<std::uint8_t> datos = lo_que_firma_la_ficha(ficha);
  if (datos.empty()) {
    return false;
  }
  return cifrado::verificar_firma(ficha.clave, gsl::span<const std::uint8_t>(datos.data(), datos.size()),
                                  gsl::span<const std::uint8_t>(ficha.firma.data(), ficha.firma.size()));
}

void escribir_ficha_firmada(Escritor& escritor, const FichaFirmada& ficha) {
  if (ficha.clave[0] != 0x04 || ficha.firma.size() < kMinimoFirmaDeFicha ||
      ficha.firma.size() > cifrado::kMaximoFirma) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(ficha.clave.data(), ficha.clave.size()));
  escritor.escribir_u64(ficha.fecha);
  escritor.escribir_u8(static_cast<std::uint8_t>(ficha.firma.size()));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(ficha.firma.data(), ficha.firma.size()));
  escribir_ficha_publica(escritor, ficha.publica);
}

void leer_ficha_firmada(Lector& lector, FichaFirmada& ficha) {
  ficha = FichaFirmada{};
  const gsl::span<const std::uint8_t> clave = lector.leer_bytes(cifrado::kBytesClavePublica);
  if (clave.size() < cifrado::kBytesClavePublica || clave[0] != 0x04) {
    lector.marcar_error();
    return;
  }
  std::copy(clave.begin(), clave.end(), ficha.clave.begin());
  ficha.fecha = lector.leer_u64();
  const std::uint8_t largo = lector.leer_u8();
  if (static_cast<std::size_t>(largo) < kMinimoFirmaDeFicha || static_cast<std::size_t>(largo) > cifrado::kMaximoFirma) {
    lector.marcar_error();
    return;
  }
  const gsl::span<const std::uint8_t> firma = lector.leer_bytes(largo);
  if (firma.size() < static_cast<std::size_t>(largo)) {
    lector.marcar_error();
    return;
  }
  ficha.firma.assign(firma.begin(), firma.end());
  leer_ficha_publica(lector, ficha.publica);
  if (!lector.ok()) {
    ficha = FichaFirmada{};
  }
}

}
