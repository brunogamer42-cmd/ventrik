#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

#include <gsl/gsl>
#include <mbedtls/md.h>

#include "common/protocol/huella_lenta.h"
#include "server/consulta.h"
#include "server/invitaciones.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;
using ventrik::cifrado::Secreto;
using ventrik::protocolo::CodigoCorto;
using ventrik::protocolo::OpcionesDeInvitacion;
using ventrik::protocolo::SecretoInvitacion;

static_assert(std::is_same_v<decltype(&hmac_del_secreto),
                             std::optional<HmacDeInvitacion> (*)(const Secreto&, const SecretoInvitacion&)>);
static_assert(std::is_same_v<decltype(&hmac_del_codigo),
                             std::optional<HmacDeInvitacion> (*)(const Secreto&, const CodigoCorto&)>);
static_assert(std::is_same_v<decltype(&vence_ms_de), std::uint64_t (*)(const OpcionesDeInvitacion&, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&usos_maximos_de), std::uint16_t (*)(const OpcionesDeInvitacion&)>);
static_assert(std::is_same_v<decltype(&invitacion_nueva),
                             std::optional<InvitacionNueva> (*)(const Secreto&, const SecretoInvitacion&,
                                                                const CodigoCorto&, const OpcionesDeInvitacion&,
                                                                const ClaveDeUsuario&, std::uint64_t)>);

TEST_CASE("Las invitaciones del servidor guardan un HMAC de 32 bytes, del tamaño de la columna de la base") {
  CHECK(std::tuple_size<HmacDeInvitacion>::value == 32);
  CHECK(std::is_same_v<HmacDeInvitacion, decltype(InvitacionNueva::secreto)>);
}

namespace {
Secreto clave_de_prueba(std::size_t largo = 32, std::uint8_t semilla = 7) {
  Secreto clave(largo);
  for (std::size_t i = 0; i < largo; ++i) {
    clave.bytes()[i] = static_cast<std::uint8_t>(semilla + i);
  }
  return clave;
}

HmacDeInvitacion hmac_esperado(const Secreto& clave, std::uint8_t clase, gsl::span<const std::uint8_t> datos) {
  std::vector<std::uint8_t> mensaje{clase};
  mensaje.insert(mensaje.end(), datos.begin(), datos.end());
  HmacDeInvitacion hmac{};
  REQUIRE(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), clave.bytes().data(), clave.size(),
                          mensaje.data(), mensaje.size(), hmac.data()) == 0);
  return hmac;
}

SecretoInvitacion secreto_de_prueba() {
  SecretoInvitacion secreto{};
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(0xA0 + i);
  }
  return secreto;
}

CodigoCorto codigo_de_prueba() { return {'K', 'X', '7', 'M', 'P', '2', 'Q', 'R'}; }

ClaveDeUsuario creador_de_prueba() {
  ClaveDeUsuario clave{};
  clave.fill(3);
  clave[0] = 4;
  return clave;
}
}

TEST_CASE("El HMAC del secreto y del código sale de Mbed TLS con su byte de clase, y sin una clave de 32 bytes no hay") {
  const Secreto clave = clave_de_prueba();
  const auto secreto = secreto_de_prueba();
  const auto codigo = codigo_de_prueba();
  const auto del_secreto = hmac_del_secreto(clave, secreto);
  const auto del_codigo = hmac_del_codigo(clave, codigo);
  REQUIRE(del_secreto);
  REQUIRE(del_codigo);
  CHECK(*del_secreto == hmac_esperado(clave, 1, secreto));
  CHECK(*del_codigo == hmac_esperado(clave, 2, codigo));
  CHECK(*del_secreto != hmac_esperado(clave, 2, secreto));
  SecretoInvitacion parecido{};
  std::copy(codigo.begin(), codigo.end(), parecido.begin());
  CHECK(hmac_del_secreto(clave, parecido) != hmac_del_codigo(clave, codigo));
  CHECK(hmac_del_secreto(clave_de_prueba(32, 8), secreto) != del_secreto);
  CHECK(hmac_del_secreto(clave, secreto) == del_secreto);
  CHECK_FALSE(hmac_del_secreto(clave_de_prueba(31), secreto));
  CHECK_FALSE(hmac_del_codigo(clave_de_prueba(33), codigo));
  CHECK_FALSE(hmac_del_secreto(Secreto{}, secreto));
  CHECK_FALSE(hmac_del_codigo(Secreto{}, codigo));
}

TEST_CASE("El HMAC del secreto y del código da siempre los mismos bytes, calculados afuera") {
  const HmacDeInvitacion del_secreto{0xEF, 0x6D, 0x01, 0x80, 0xD7, 0x8D, 0x41, 0x97, 0xC0, 0x29, 0x5C,
                                     0x92, 0xA6, 0x80, 0xF5, 0xDF, 0x74, 0x1D, 0xFE, 0x8B, 0xBB, 0xA1,
                                     0x81, 0xE7, 0x70, 0xBE, 0xEC, 0x68, 0xDE, 0x48, 0x5C, 0xEF};
  const HmacDeInvitacion del_codigo{0x9A, 0x64, 0xA0, 0x3C, 0x03, 0x5F, 0x78, 0x3F, 0xEF, 0xB2, 0xCF,
                                    0x6E, 0x30, 0x9F, 0x7B, 0xC3, 0x58, 0xBF, 0x50, 0x63, 0xC9, 0x76,
                                    0xE8, 0x0C, 0xB5, 0x9B, 0x4E, 0xA1, 0x55, 0xFD, 0x01, 0x2D};
  CHECK(hmac_del_secreto(clave_de_prueba(), secreto_de_prueba()) == del_secreto);
  CHECK(hmac_del_codigo(clave_de_prueba(), codigo_de_prueba()) == del_codigo);
}

TEST_CASE("Cada vencimiento y cada cantidad de usos de una invitación da lo que dice la tabla") {
  const std::uint64_t ahora = 1800000000000ull;
  OpcionesDeInvitacion opciones;
  for (std::uint8_t i = 0; i < ventrik::protocolo::kVencimientosDeInvitacion.size(); ++i) {
    opciones.vence = i;
    const std::uint64_t segundos = ventrik::protocolo::kVencimientosDeInvitacion[i];
    CHECK(vence_ms_de(opciones, ahora) == (segundos == 0 ? 0 : ahora + segundos * 1000));
  }
  opciones.vence = 0;
  CHECK(vence_ms_de(opciones, ahora) == ahora + 1800000);
  opciones.vence = 6;
  CHECK(vence_ms_de(opciones, ahora) == 0);
  for (const std::uint8_t fuera : {std::uint8_t{7}, std::uint8_t{255}}) {
    opciones.vence = fuera;
    CHECK(vence_ms_de(opciones, ahora) == ahora);
  }
  OpcionesDeInvitacion usos;
  for (std::uint8_t i = 0; i < ventrik::protocolo::kUsosDeInvitacion.size(); ++i) {
    usos.usos = i;
    CHECK(usos_maximos_de(usos) == ventrik::protocolo::kUsosDeInvitacion[i]);
    usos.un_solo_uso = true;
    CHECK(usos_maximos_de(usos) == 1);
    usos.un_solo_uso = false;
  }
  usos.usos = 0;
  CHECK(usos_maximos_de(usos) == 0);
  usos.usos = 7;
  CHECK(usos_maximos_de(usos) == 1);
  usos.usos = 200;
  CHECK(usos_maximos_de(usos) == 1);
}

TEST_CASE("La invitación nueva lleva los dos HMAC, las fechas, los usos y las opciones, y se usa por el código") {
  const Secreto clave = clave_de_prueba();
  const std::uint64_t ahora = ventrik::servidor::ahora_ms();
  OpcionesDeInvitacion opciones;
  opciones.vence = 1;
  opciones.usos = 2;
  opciones.sin_contrasena = true;
  opciones.temporal = true;
  const auto nueva = invitacion_nueva(clave, secreto_de_prueba(), codigo_de_prueba(), opciones, creador_de_prueba(), ahora);
  REQUIRE(nueva);
  CHECK(nueva->secreto == *hmac_del_secreto(clave, secreto_de_prueba()));
  REQUIRE(nueva->codigo);
  CHECK(*nueva->codigo == *hmac_del_codigo(clave, codigo_de_prueba()));
  CHECK(nueva->creador == creador_de_prueba());
  CHECK(nueva->creada_ms == ahora);
  CHECK(nueva->vence_ms == ahora + 3600000);
  CHECK(nueva->usos_maximos == 5);
  CHECK(nueva->sin_contrasena);
  CHECK(nueva->temporal);
  CHECK_FALSE(nueva->un_solo_uso);
  OpcionesDeInvitacion una_vez;
  una_vez.un_solo_uso = true;
  una_vez.vence = 6;
  const auto unica = invitacion_nueva(clave, secreto_de_prueba(), codigo_de_prueba(), una_vez, creador_de_prueba(), ahora);
  REQUIRE(unica);
  CHECK(unica->un_solo_uso);
  CHECK(unica->usos_maximos == 1);
  CHECK(unica->vence_ms == 0);
  CHECK_FALSE(invitacion_nueva(clave_de_prueba(16), secreto_de_prueba(), codigo_de_prueba(), opciones, creador_de_prueba(),
                               ahora));
  OpcionesDeInvitacion rotas;
  rotas.vence = 7;
  CHECK_FALSE(invitacion_nueva(clave, secreto_de_prueba(), codigo_de_prueba(), rotas, creador_de_prueba(), ahora));
  rotas = OpcionesDeInvitacion{};
  rotas.usos = 7;
  CHECK_FALSE(invitacion_nueva(clave, secreto_de_prueba(), codigo_de_prueba(), rotas, creador_de_prueba(), ahora));

  auto base = Base::abrir(L"", "General");
  REQUIRE(base);
  const auto id = base->crear_invitacion(*nueva, ahora);
  REQUIRE(id);
  const auto codigo = hmac_del_codigo(clave, codigo_de_prueba());
  REQUIRE(codigo);
  const auto uso = base->usar_invitacion(*codigo, true, creador_de_prueba(), ahora + 1);
  CHECK(uso.uso == UsoDeInvitacion::usada);
  CHECK(uso.id == *id);
  CHECK(uso.sin_contrasena);
  CHECK(uso.temporal);
  CHECK(base->buscar_invitacion(*hmac_del_secreto(clave, secreto_de_prueba()), false, ahora + 1)->usos == 1);
  CHECK(base->usar_invitacion(*codigo, true, creador_de_prueba(), ahora + 3600000).uso == UsoDeInvitacion::vencida);
}

static_assert(std::is_same_v<decltype(&sumar_huella_lenta),
                             void (*)(InvitacionNueva&, const CodigoCorto&, const ventrik::protocolo::ConfigDeRed&,
                                      const ventrik::cifrado::Huella::Bytes&)>);

TEST_CASE("Filtro6674 huella lenta de la invitacion: busqueda del codigo y prueba atada a la huella del servidor") {
  ventrik::protocolo::ConfigDeRed red;
  red.usar_relay = true;
  red.relays.resize(2);
  red.relays[0].huella.fill(5);
  red.relays[1].huella.fill(6);
  ventrik::cifrado::Huella::Bytes huella_servidor{};
  huella_servidor.fill(9);
  ventrik::cifrado::Huella::Bytes otra_huella{};
  otra_huella.fill(8);
  InvitacionNueva nueva;
  sumar_huella_lenta(nueva, codigo_de_prueba(), red, huella_servidor);
  const auto lento = ventrik::protocolo::huella_lenta(codigo_de_prueba());
  REQUIRE(lento);
  REQUIRE(nueva.huella_lenta);
  CHECK(*nueva.huella_lenta == lento->busqueda);
  CHECK(ventrik::protocolo::prueba_lenta_valida(*lento, huella_servidor, nueva.prueba_lenta));
  CHECK_FALSE(ventrik::protocolo::prueba_lenta_valida(*lento, otra_huella, nueva.prueba_lenta));
  const std::array<std::uint8_t, 32> en_cero{};
  auto apagado = red;
  apagado.usar_relay = false;
  InvitacionNueva sin_usar;
  sumar_huella_lenta(sin_usar, codigo_de_prueba(), apagado, huella_servidor);
  CHECK_FALSE(sin_usar.huella_lenta);
  CHECK(sin_usar.prueba_lenta == en_cero);
  auto vacio = red;
  vacio.relays.clear();
  InvitacionNueva sin_relays;
  sumar_huella_lenta(sin_relays, codigo_de_prueba(), vacio, huella_servidor);
  CHECK_FALSE(sin_relays.huella_lenta);
  CHECK(sin_relays.prueba_lenta == en_cero);
}
