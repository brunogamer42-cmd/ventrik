#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <gsl/gsl>

#include "client/invitacion.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"

namespace {

using namespace ventrik;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

protocolo::ReglasDeEnlace reglas_de(bool con_redes) {
  protocolo::ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = con_redes;
  if (con_redes) {
    reglas.redes = {red::Subred{red::Direccion{0xC0A80000, 0}, 16}, red::Subred{red::Direccion{0x0A000000, 0}, 8}};
  }
  return reglas;
}

void probar_invitacion(std::string_view texto, bool con_redes) {
  const protocolo::ReglasDeEnlace reglas = reglas_de(con_redes);
  const cliente::InvitacionLeida leida = cliente::leer_invitacion(texto, reglas);
  if (const auto otro = protocolo::leer_enlace(texto, reglas); otro && std::holds_alternative<protocolo::EnlaceDeDirectorio>(*otro)) {
    exigir(leida.lectura == cliente::LecturaDeInvitacion::ilegible);
  }
  switch (leida.lectura) {
    case cliente::LecturaDeInvitacion::vacia:
    case cliente::LecturaDeInvitacion::ilegible:
      exigir(!leida.uso && !leida.huella && leida.direcciones.empty());
      return;
    case cliente::LecturaDeInvitacion::codigo:
      exigir(leida.uso && leida.uso->clase == protocolo::ClaseDeInvitacion::codigo_corto);
      exigir(!leida.huella && leida.direcciones.empty());
      exigir(protocolo::leer_codigo_corto(protocolo::codigo_a_texto(leida.uso->codigo)) == leida.uso->codigo);
      return;
    case cliente::LecturaDeInvitacion::enlace:
      break;
  }
  exigir(texto.size() <= protocolo::kMaximoLargoDeEnlace);
  exigir(leida.uso && leida.uso->clase == protocolo::ClaseDeInvitacion::enlace && leida.huella);
  exigir(leida.direcciones.size() <= protocolo::kMaximoCaminosDirectos);
  for (const red::Direccion& direccion : leida.direcciones) {
    exigir(protocolo::es_direccion_aceptable(direccion, reglas));
  }
  if (leida.direcciones.empty()) {
    return;
  }
  const std::string otra_vez =
      cliente::enlace_para_compartir(leida.uso->secreto, *leida.huella, protocolo::Caminos{}, leida.direcciones);
  const cliente::InvitacionLeida releida = cliente::leer_invitacion(otra_vez, reglas);
  exigir(releida.lectura == cliente::LecturaDeInvitacion::enlace);
  exigir(releida.huella == leida.huella && releida.uso->secreto == leida.uso->secreto);
  for (const red::Direccion& direccion : releida.direcciones) {
    exigir(std::any_of(leida.direcciones.begin(), leida.direcciones.end(), [&](const red::Direccion& antes) {
      return red::normalizada(antes) == red::normalizada(direccion);
    }));
  }
}

void probar_compartir(gsl::span<const std::uint8_t> datos) {
  protocolo::SecretoInvitacion secreto{};
  cifrado::Huella::Bytes huella{};
  if (datos.size() < secreto.size() + huella.size()) {
    return;
  }
  std::copy_n(datos.begin(), secreto.size(), secreto.begin());
  std::copy_n(datos.begin() + secreto.size(), huella.size(), huella.begin());
  std::vector<red::Direccion> extra;
  for (auto resto = datos.subspan(secreto.size() + huella.size()); resto.size() >= 6; resto = resto.subspan(6)) {
    red::Direccion direccion;
    direccion.ipv4 = 0x0A000000u | (static_cast<std::uint32_t>(resto[0]) << 16) |
                     (static_cast<std::uint32_t>(resto[1]) << 8) | resto[2];
    direccion.puerto = static_cast<std::uint16_t>(1024 + ((resto[3] << 8 | resto[4]) % 64000));
    extra.push_back(direccion);
  }
  const std::string enlace = cliente::enlace_para_compartir(secreto, huella, protocolo::Caminos{}, extra);
  exigir(enlace.size() <= protocolo::kMaximoLargoDeEnlace);
  if (extra.empty()) {
    return;
  }
  const cliente::InvitacionLeida leida = cliente::leer_invitacion(enlace, reglas_de(true));
  exigir(leida.lectura == cliente::LecturaDeInvitacion::enlace);
  exigir(leida.huella == huella && leida.uso->secreto == secreto);
  exigir(!leida.direcciones.empty() && leida.direcciones.size() <= protocolo::kMaximoCaminosDirectos);
  exigir(red::normalizada(leida.direcciones.front()) == red::normalizada(extra.front()));
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  const std::string_view texto(reinterpret_cast<const char*>(resto.data()), resto.size());
  switch (datos[0] % 3) {
    case 0:
      probar_invitacion(texto, false);
      break;
    case 1:
      probar_invitacion(texto, true);
      break;
    default:
      probar_compartir(resto);
      break;
  }
  return 0;
}
