#include "common/protocol/huella_lenta.h"

#include <algorithm>
#include <string>

#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
extern "C" {
#include <mbedtls/constant_time.h>
}

namespace ventrik::protocolo {

namespace {
constexpr char kSalCodigoCorto[] = "ventrik-codigo-corto-1";
}

std::optional<CodigoLento> huella_lenta(const CodigoCorto& codigo) {
  std::string texto = codigo_a_texto(codigo);
  if (texto.empty()) {
    return std::nullopt;
  }

  const gsl::span<const std::uint8_t> sal(reinterpret_cast<const std::uint8_t*>(kSalCodigoCorto), sizeof(kSalCodigoCorto) - 1);
  std::array<std::uint8_t, kBytesHuellaLenta + kBytesPruebaLenta> salida{};
  const bool ok = cifrado::derivar_argon2(texto, sal, kArgon2HuellaLenta, gsl::span<std::uint8_t>(salida));
  mbedtls_platform_zeroize(texto.data(), texto.size());
  if (!ok) {
    cifrado::borrar(salida);
    return std::nullopt;
  }

  CodigoLento lento;
  std::copy_n(salida.begin(), kBytesHuellaLenta, lento.busqueda.begin());
  std::copy_n(salida.begin() + kBytesHuellaLenta, kBytesPruebaLenta, lento.clave.begin());
  cifrado::borrar(salida);
  return lento;
}

std::optional<PruebaLenta> prueba_lenta(const PruebaLenta& clave, const cifrado::Huella::Bytes& huella_servidor) {
  PruebaLenta salida{};
  const mbedtls_md_info_t* const info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (info == nullptr) {
    return std::nullopt;
  }
  if (mbedtls_md_hmac(info, clave.data(), clave.size(), huella_servidor.data(), huella_servidor.size(), salida.data()) != 0) {
    return std::nullopt;
  }
  return salida;
}

bool prueba_lenta_valida(const CodigoLento& lento, const cifrado::Huella::Bytes& huella_servidor,
                         const PruebaLenta& prueba) {
  const std::optional<PruebaLenta> esperada = prueba_lenta(lento.clave, huella_servidor);
  if (!esperada.has_value()) {
    return false;
  }
  return mbedtls_ct_memcmp(esperada->data(), prueba.data(), prueba.size()) == 0;
}

}
