#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "common/red/red.h"
#include "common/textos.h"
#include "directory/registro_directorio.h"
#include <doctest/doctest.h>

namespace {

struct Lineas {
  std::mutex candado;
  std::vector<std::string> todas;
  ventrik::servidor::Registro::Escribir escribir() {
    return [this](const std::string& linea) {
      const std::lock_guard<std::mutex> cerrado(candado);
      todas.push_back(linea);
    };
  }
  std::size_t cuantas() {
    const std::lock_guard<std::mutex> cerrado(candado);
    return todas.size();
  }
};

}  // namespace

TEST_CASE("EventoConSuClave") {
  using ventrik::directorio::EventoDirectorio;
  using ventrik::directorio::clave_de;
  CHECK(std::string(ventrik::nombre_de_clave(clave_de(EventoDirectorio::arranco))) == "directorio_evento_arranco");
  for (std::size_t i = 0; i < static_cast<std::size_t>(EventoDirectorio::cantidad); ++i) {
    const auto evento = static_cast<EventoDirectorio>(i);
    const std::string nombre(ventrik::nombre_de_clave(clave_de(evento)));
    CAPTURE(i);
    CAPTURE(nombre);
    CHECK(nombre.rfind("directorio_evento_", 0) == 0);
  }
}

TEST_CASE("SilencioPorIpTreintaSegundos") {
  using namespace std::chrono_literals;
  using ventrik::directorio::EventoDirectorio;
  Lineas lineas;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const ventrik::red::Direccion ip{0xCB007107, 40000};
  ventrik::directorio::RegistroDelDirectorio registro(ventrik::elegir_idioma("en"), lineas.escribir());
  registro.avisar(EventoDirectorio::no_es_tls, ip, t0);
  registro.avisar(EventoDirectorio::no_es_tls, ip, t0 + 29s);
  Sleep(200);
  CHECK(lineas.cuantas() == 1);
  registro.avisar(EventoDirectorio::no_es_tls, ip, t0 + 31s);
  Sleep(200);
  CHECK(lineas.cuantas() == 2);
  CHECK(registro.veces(EventoDirectorio::no_es_tls) == 3);
}

TEST_CASE("TablaLlenaNoBorraLosSilencios") {
  using namespace std::chrono_literals;
  using ventrik::directorio::EventoDirectorio;
  Lineas lineas;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto idioma = ventrik::elegir_idioma("en");
  ventrik::directorio::RegistroDelDirectorio registro(idioma, lineas.escribir());
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoSilencios; ++i) {
    registro.avisar(EventoDirectorio::no_es_tls, ventrik::red::Direccion{0x0B000000u + i, 40000}, t0);
  }
  Sleep(500);
  const std::size_t antes = lineas.cuantas();
  registro.avisar(EventoDirectorio::no_es_tls, ventrik::red::Direccion{0x0C000001u, 40000}, t0 + 1s);
  registro.avisar(EventoDirectorio::no_es_tls, ventrik::red::Direccion{0x0B000000u, 40000}, t0 + 2s);
  registro.avisar(EventoDirectorio::no_es_tls, ventrik::red::Direccion{0x0C000002u, 40000}, t0 + 3s);
  Sleep(200);
  REQUIRE(lineas.cuantas() == antes + 1);
  const std::string perdidos(ventrik::texto(idioma, ventrik::Clave::directorio_avisos_perdidos));
  const std::string evento(ventrik::texto(idioma, ventrik::Clave::directorio_evento_no_es_tls));
  const std::lock_guard<std::mutex> cerrado(lineas.candado);
  CHECK(lineas.todas.back().find(perdidos) == 0);
  CHECK(lineas.todas.back().find(evento) != std::string::npos);
  CHECK(registro.veces(EventoDirectorio::no_es_tls) == ventrik::relay::kMaximoSilencios + 3);
}
