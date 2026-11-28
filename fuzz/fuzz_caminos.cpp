#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include <gsl/gsl>

#include "common/protocol/caminos.h"
#include "common/red/red.h"

namespace {

using namespace ventrik;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

bool iguales(gsl::span<const std::uint8_t> a, gsl::span<const std::uint8_t> b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end());
}

template <typename T>
void ida_y_vuelta(gsl::span<const std::uint8_t> datos, void (*leer)(protocolo::Lector&, T&),
                  void (*escribir)(protocolo::Escritor&, const T&)) {
  protocolo::Lector lector(datos);
  T valor{};
  leer(lector, valor);
  if (!lector.ok()) {
    return;
  }
  protocolo::Escritor escritor;
  escribir(escritor, valor);
  exigir(escritor.ok());
  exigir(iguales(escritor.datos(), datos.first(datos.size() - lector.restante())));
}

void exigir_camino(const protocolo::Camino& camino, const protocolo::ReglasDeEnlace& reglas) {
  if (camino.tipo == protocolo::TipoDeCamino::nombre) {
    exigir(protocolo::es_nombre_de_host_valido(camino.nombre) && camino.direccion.puerto >= 1024);
  } else {
    exigir(protocolo::es_direccion_aceptable(camino.direccion, reglas));
  }
}

template <typename T>
void exigir_rearmado(const T& enlace, const protocolo::ReglasDeEnlace& reglas) {
  const std::string texto = protocolo::armar_enlace(enlace);
  exigir(!texto.empty() && texto.size() <= protocolo::kMaximoLargoDeEnlace);
  const auto otra_vez = protocolo::leer_enlace(texto, reglas);
  exigir(otra_vez && std::holds_alternative<T>(*otra_vez));
  exigir(protocolo::armar_enlace(std::get<T>(*otra_vez)) == texto);
}

void probar_enlace(std::string_view texto, bool esta_pc) {
  protocolo::ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = esta_pc;
  if (esta_pc) {
    reglas.redes = {red::Subred{red::Direccion{0xC0A80000, 0}, 16}, red::Subred{red::Direccion{0x0A000000, 0}, 8}};
  }
  const auto enlace = protocolo::leer_enlace(texto, reglas);
  if (!enlace) {
    return;
  }
  exigir(texto.size() <= protocolo::kMaximoLargoDeEnlace);
  if (const auto* invitacion = std::get_if<protocolo::EnlaceDeInvitacion>(&*enlace)) {
    exigir(!invitacion->caminos.directos.empty() || invitacion->caminos.relay);
    exigir(invitacion->caminos.directos.size() <= protocolo::kMaximoCaminosDirectos);
    for (const auto& camino : invitacion->caminos.directos) {
      exigir_camino(camino, reglas);
    }
    if (invitacion->caminos.relay) {
      exigir_camino(invitacion->caminos.relay->camino, reglas);
    }
    exigir_rearmado(*invitacion, reglas);
  } else if (const auto* relay = std::get_if<protocolo::EnlaceDeRelay>(&*enlace)) {
    exigir_camino(relay->camino, reglas);
    exigir_rearmado(*relay, reglas);
  } else if (const auto* directorio = std::get_if<protocolo::EnlaceDeDirectorio>(&*enlace)) {
    exigir_camino(directorio->camino, reglas);
    exigir(protocolo::armar_enlace(*directorio).rfind("ventrik://directorio/", 0) == 0);
    exigir_rearmado(*directorio, reglas);
  } else {
    const auto& corto = std::get<protocolo::EnlaceCorto>(*enlace);
    exigir(protocolo::leer_codigo_corto(protocolo::codigo_a_texto(corto.codigo)) == corto.codigo);
    exigir_rearmado(corto, reglas);
  }
}

void probar_config(gsl::span<const std::uint8_t> datos) {
  protocolo::Lector lector(datos);
  protocolo::ConfigDeRed config;
  protocolo::leer_config_de_red(lector, config);
  if (lector.ok()) {
    exigir(protocolo::es_config_de_red_valida(config));
  }
  ida_y_vuelta(datos, protocolo::leer_config_de_red, protocolo::escribir_config_de_red);
}

void probar_codigo(std::string_view texto) {
  const auto codigo = protocolo::leer_codigo_corto(texto);
  if (!codigo) {
    return;
  }
  const std::string escrito = protocolo::codigo_a_texto(*codigo);
  exigir(escrito.size() == 9 && escrito[4] == '-');
  exigir(protocolo::leer_codigo_corto(escrito) == codigo);
}

void probar_texto_de_direccion(std::string_view texto) {
  if (const auto direccion = red::leer_direccion(texto)) {
    exigir(red::leer_direccion(red::a_texto(*direccion)) == direccion);
    exigir(red::misma_ip(red::normalizada(*direccion), *direccion));
    exigir(red::clave_de_ip(red::normalizada(*direccion)) == red::clave_de_ip(*direccion));
  }
  if (const auto bytes = red::leer_ipv6(texto)) {
    const std::string escrito = red::ipv6_a_texto(*bytes);
    exigir(red::leer_ipv6(escrito) == bytes);
    exigir(red::ipv6_a_texto(*red::leer_ipv6(escrito)) == escrito);
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  const std::string_view texto(reinterpret_cast<const char*>(resto.data()), resto.size());
  switch (datos[0] % 9) {
    case 0:
      ida_y_vuelta(resto, ventrik::protocolo::leer_direccion, ventrik::protocolo::escribir_direccion);
      break;
    case 1:
      ida_y_vuelta(resto, ventrik::protocolo::leer_camino, ventrik::protocolo::escribir_camino);
      break;
    case 2:
      ida_y_vuelta(resto, ventrik::protocolo::leer_relay, ventrik::protocolo::escribir_relay);
      break;
    case 3:
      ida_y_vuelta(resto, ventrik::protocolo::leer_caminos, ventrik::protocolo::escribir_caminos);
      break;
    case 4:
      probar_config(resto);
      break;
    case 5:
      probar_codigo(texto);
      break;
    case 6:
      probar_enlace(texto, false);
      break;
    case 7:
      probar_enlace(texto, true);
      break;
    default:
      probar_texto_de_direccion(texto);
      break;
  }
  return 0;
}
