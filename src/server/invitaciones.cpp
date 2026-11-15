#include "server/invitaciones.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include <gsl/gsl>
#include <mbedtls/md.h>

#include "common/protocol/huella_lenta.h"

namespace ventrik::servidor {
namespace {
std::optional<HmacDeInvitacion> hmac_de_clase(const cifrado::Secreto& clave, std::uint8_t clase,
                                               gsl::span<const std::uint8_t> datos) {
  if (clave.size() != 32) {
    return std::nullopt;
  }
  const mbedtls_md_info_t* informacion = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (informacion == nullptr) {
    return std::nullopt;
  }
  std::array<std::uint8_t, 1 + protocolo::kBytesSecretoInvitacion> mensaje{};
  if (datos.size() >= mensaje.size()) {
    cifrado::borrar(mensaje);
    return std::nullopt;
  }
  mensaje[0] = clase;
  std::copy(datos.begin(), datos.end(), mensaje.begin() + 1);
  const std::size_t largo = 1 + datos.size();
  HmacDeInvitacion hmac{};
  const int resultado = mbedtls_md_hmac(informacion, clave.bytes().data(), clave.size(), mensaje.data(), largo,
                                        hmac.data());
  cifrado::borrar(mensaje);
  if (resultado != 0) {
    return std::nullopt;
  }
  return hmac;
}
}

std::optional<HmacDeInvitacion> hmac_del_secreto(const cifrado::Secreto& clave,
                                                   const protocolo::SecretoInvitacion& secreto) {
  return hmac_de_clase(clave, 1, gsl::span<const std::uint8_t>(secreto.data(), secreto.size()));
}

std::optional<HmacDeInvitacion> hmac_del_codigo(const cifrado::Secreto& clave,
                                                  const protocolo::CodigoCorto& codigo) {
  return hmac_de_clase(clave, 2, gsl::span<const std::uint8_t>(codigo.data(), codigo.size()));
}

std::uint64_t vence_ms_de(const protocolo::OpcionesDeInvitacion& opciones, std::uint64_t ahora_ms) {
  if (static_cast<std::size_t>(opciones.vence) >= protocolo::kVencimientosDeInvitacion.size()) {
    return ahora_ms;
  }
  const std::uint64_t segundos = protocolo::kVencimientosDeInvitacion[opciones.vence];
  if (segundos == 0) {
    return 0;
  }
  return ahora_ms + segundos * 1000;
}

std::uint16_t usos_maximos_de(const protocolo::OpcionesDeInvitacion& opciones) {
  if (opciones.un_solo_uso) {
    return 1;
  }
  if (static_cast<std::size_t>(opciones.usos) >= protocolo::kUsosDeInvitacion.size()) {
    return 1;
  }
  return protocolo::kUsosDeInvitacion[opciones.usos];
}

std::optional<InvitacionNueva> invitacion_nueva(const cifrado::Secreto& clave,
                                                  const protocolo::SecretoInvitacion& secreto,
                                                  const protocolo::CodigoCorto& codigo,
                                                  const protocolo::OpcionesDeInvitacion& opciones,
                                                  const ClaveDeUsuario& creador, std::uint64_t ahora_ms) {
  if (!protocolo::es_opciones_de_invitacion_validas(opciones)) {
    return std::nullopt;
  }
  const auto hmac_secreto = hmac_del_secreto(clave, secreto);
  const auto hmac_codigo = hmac_del_codigo(clave, codigo);
  if (!hmac_secreto || !hmac_codigo) {
    return std::nullopt;
  }
  InvitacionNueva nueva{};
  nueva.secreto = *hmac_secreto;
  nueva.codigo = *hmac_codigo;
  nueva.creador = creador;
  nueva.creada_ms = ahora_ms;
  nueva.vence_ms = vence_ms_de(opciones, ahora_ms);
  nueva.usos_maximos = usos_maximos_de(opciones);
  nueva.sin_contrasena = opciones.sin_contrasena;
  nueva.temporal = opciones.temporal;
  nueva.un_solo_uso = opciones.un_solo_uso;
  return nueva;
}

void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red,
                        const cifrado::Huella::Bytes& huella_servidor) {
  if (!red.usar_relay || red.relays.empty()) {
    return;
  }
  const auto lento = protocolo::huella_lenta(codigo);
  if (!lento) {
    return;
  }
  const auto prueba = protocolo::prueba_lenta(lento->clave, huella_servidor);
  if (!prueba) {
    return;
  }
  nueva.huella_lenta = lento->busqueda;
  nueva.prueba_lenta = *prueba;
}
}
