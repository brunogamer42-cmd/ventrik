#include <winsock2.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "directorio_vuelta_de_prueba.h"
#include "directory/resolutor.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using caminos_de_prueba::ip;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::anotacion;
using vuelta_de_prueba::saludar;
using vuelta_de_prueba::servidor_nuevo;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {

struct Cambiante {
  std::mutex candado;
  std::vector<red::Direccion> respuesta;
  std::atomic<int> llamadas{0};

  Resolver resolver() {
    return [this](std::string_view, std::uint16_t puerto) {
      std::lock_guard<std::mutex> lock(candado);
      ++llamadas;
      auto salida = respuesta;
      for (auto& direccion : salida) {
        direccion.puerto = puerto;
      }
      return salida;
    };
  }

  void poner(std::vector<red::Direccion> nueva) {
    std::lock_guard<std::mutex> lock(candado);
    respuesta = std::move(nueva);
  }
};

red::ClaveDeIp quien_de(std::uint8_t numero) {
  red::ClaveDeIp quien{};
  quien[0] = numero;
  quien[1] = 1;
  return quien;
}

std::optional<std::vector<red::Direccion>> esperar_respuesta(Resolutor& resolutor, const std::string& nombre) {
  for (int vuelta = 0; vuelta < 500; ++vuelta) {
    if (auto respuesta = resolutor.buscar(nombre, 7700, quien_de(1), Reloj::now())) {
      return respuesta;
    }
    std::this_thread::sleep_for(milliseconds(10));
  }
  return std::nullopt;
}

}

TEST_CASE("FallaDeDnsConservaLaUltimaIpBuena") {
  Cambiante dns;
  dns.poner({ip("203.0.113.9:7700")});
  Resolutor resolutor(dns.resolver());
  const auto primera = esperar_respuesta(resolutor, "casa.ejemplo");
  REQUIRE(primera.has_value());
  REQUIRE(primera->size() == 1);

  dns.poner({});
  const auto vieja = resolutor.buscar("casa.ejemplo", 7700, quien_de(1), Reloj::now() + std::chrono::minutes(11));
  REQUIRE(vieja.has_value());
  CHECK(vieja->size() == 1);
  for (int paso = 0; paso < 500 && dns.llamadas < 2; ++paso) {
    std::this_thread::sleep_for(milliseconds(10));
  }
  REQUIRE(dns.llamadas >= 2);
  std::this_thread::sleep_for(milliseconds(300));

  const auto despues = resolutor.buscar("casa.ejemplo", 7700, quien_de(1), Reloj::now());
  REQUIRE(despues.has_value());
  REQUIRE(despues->size() == 1);
  CHECK(red::misma_ip((*despues)[0], ip("203.0.113.9:7700")));
}

TEST_CASE("NombreQueNuncaResolvioSigueDandoVacio") {
  Cambiante dns;
  Resolutor resolutor(dns.resolver());
  const auto respuesta = esperar_respuesta(resolutor, "malo.ejemplo");
  REQUIRE(respuesta.has_value());
  CHECK(respuesta->empty());
}

TEST_CASE("NombreDeLaCasaQueNoResuelveCuentaComoEsperando") {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.direccion_publica = "casa.ventrik.example";
  auto identidad = prueba::identidad_nueva();
  RegistroDelDirectorio registro{elegir_idioma("es"), [](const std::string&) {}};
  auto llamadas = std::make_shared<std::atomic<int>>(0);
  const auto resolver = [llamadas](std::string_view, std::uint16_t) {
    ++*llamadas;
    return std::vector<red::Direccion>{};
  };
  Directorio directorio(identidad, std::move(opciones), nullptr, registro, resolver, vuelta_de_prueba::sin_redes);
  REQUIRE(directorio.escuchar());
  const auto puerto = directorio.puerto();
  const auto huella = directorio.huella();
  Bombeo<false> bombeo(directorio);
  REQUIRE(prueba::esperar_que([&] { return llamadas->load() >= 1; }, seconds(5)));
  std::this_thread::sleep_for(milliseconds(300));

  prueba::ConsultaDePrueba consulta(puerto, huella);
  const auto desafio = saludar(consulta);
  consulta.mandar(anotacion(servidor_nuevo(), huella, desafio.desafio, directorio_de_prueba::anotada_directa()));
  const auto negado = consulta.esperar<protocolo::DirectorioNegado>();
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::no_permitido);
  CHECK(negado->segundos_de_espera == 10);
}
