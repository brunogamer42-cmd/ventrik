#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "caminos_de_prueba.h"
#include "directory/resolutor.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using caminos_de_prueba::ip;

namespace {
struct Falso {
  std::mutex candado;
  std::condition_variable aviso;
  std::vector<std::string> llamadas;
  std::vector<std::thread::id> hilos;
  std::map<std::string, std::vector<red::Direccion>> respuestas;
  bool abierta = true;

  Resolver resolver() {
    return [this](std::string_view nombre, std::uint16_t puerto) {
      std::unique_lock<std::mutex> lock(candado);
      llamadas.emplace_back(nombre);
      hilos.push_back(std::this_thread::get_id());
      aviso.notify_all();
      aviso.wait(lock, [this] { return abierta; });
      std::vector<red::Direccion> salida;
      const auto it = respuestas.find(std::string(nombre));
      if (it != respuestas.end()) {
        salida = it->second;
        for (auto& direccion : salida) {
          direccion.puerto = puerto;
        }
      }
      return salida;
    };
  }

  void poner(const std::string& nombre, std::vector<red::Direccion> direcciones) {
    std::lock_guard<std::mutex> lock(candado);
    respuestas[nombre] = std::move(direcciones);
  }

  void cerrar() {
    std::lock_guard<std::mutex> lock(candado);
    abierta = false;
  }

  void abrir() {
    std::lock_guard<std::mutex> lock(candado);
    abierta = true;
    aviso.notify_all();
  }

  bool esperar_llamadas(std::size_t cuantas) {
    std::unique_lock<std::mutex> lock(candado);
    return aviso.wait_for(lock, std::chrono::seconds(5), [&] { return llamadas.size() >= cuantas; });
  }

  std::size_t cuantas() {
    std::lock_guard<std::mutex> lock(candado);
    return llamadas.size();
  }

  std::size_t veces(const std::string& nombre) {
    std::lock_guard<std::mutex> lock(candado);
    std::size_t total = 0;
    for (const auto& llamada : llamadas) {
      total += llamada == nombre ? 1 : 0;
    }
    return total;
  }
};

red::ClaveDeIp quien_de(std::uint8_t numero) {
  red::ClaveDeIp quien{};
  quien[0] = numero;
  quien[1] = 1;
  return quien;
}

std::optional<std::vector<red::Direccion>> esperar_respuesta(Resolutor& resolutor, const std::string& nombre,
                                                              const red::ClaveDeIp& quien) {
  for (int vuelta = 0; vuelta < 500; ++vuelta) {
    if (auto respuesta = resolutor.buscar(nombre, 7700, quien, Reloj::now())) {
      return respuesta;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return std::nullopt;
}
}

TEST_CASE("NombreSeResuelveEnOtroHilo") {
  Falso falso;
  falso.poner("casa.ejemplo", {ip("203.0.113.9:7700")});
  Resolutor resolutor(falso.resolver());
  CHECK_FALSE(resolutor.buscar("casa.ejemplo", 7700, quien_de(1), Reloj::now()).has_value());
  const auto respuesta = esperar_respuesta(resolutor, "casa.ejemplo", quien_de(1));
  REQUIRE(respuesta.has_value());
  REQUIRE(respuesta->size() == 1);
  CHECK(red::misma_ip((*respuesta)[0], ip("203.0.113.9:7700")));
  CHECK((*respuesta)[0].puerto == 7700);
  REQUIRE(falso.esperar_llamadas(1));
  std::lock_guard<std::mutex> lock(falso.candado);
  CHECK(falso.hilos[0] != std::this_thread::get_id());
}

TEST_CASE("SoloPublicas") {
  Falso falso;
  falso.poner("mezcla.ejemplo", {ip("127.0.0.1:7700"), ip("10.0.0.5:7700"), ip("100.64.0.9:7700"), ip("203.0.113.9:7700")});
  Resolutor resolutor(falso.resolver());
  const auto respuesta = esperar_respuesta(resolutor, "mezcla.ejemplo", quien_de(1));
  REQUIRE(respuesta.has_value());
  REQUIRE(respuesta->size() == 1);
  CHECK(red::misma_ip((*respuesta)[0], ip("203.0.113.9:7700")));
}

TEST_CASE("SoloIpv4EnEstePaso") {
  Falso falso;
  falso.poner("doble.ejemplo", {ip("[2001:db8::1]:7700"), ip("203.0.113.10:7700")});
  falso.poner("solo6.ejemplo", {ip("[2001:db8::2]:7700")});
  Resolutor resolutor(falso.resolver());
  const auto doble = esperar_respuesta(resolutor, "doble.ejemplo", quien_de(1));
  REQUIRE(doble.has_value());
  REQUIRE(doble->size() == 1);
  CHECK((*doble)[0].familia == red::Familia::ipv4);
  const auto solo6 = esperar_respuesta(resolutor, "solo6.ejemplo", quien_de(2));
  REQUIRE(solo6.has_value());
  CHECK(solo6->empty());
}

TEST_CASE("NombreResueltoDuraDiezMinutos") {
  Falso falso;
  falso.poner("casa.ejemplo", {ip("203.0.113.9:7700")});
  Resolutor resolutor(falso.resolver());
  REQUIRE(esperar_respuesta(resolutor, "casa.ejemplo", quien_de(1)).has_value());
  REQUIRE(falso.cuantas() == 1);
  const auto ahora = Reloj::now();
  const auto a_los_nueve = resolutor.buscar("casa.ejemplo", 7700, quien_de(1), ahora + std::chrono::minutes(9));
  REQUIRE(a_los_nueve.has_value());
  CHECK(a_los_nueve->size() == 1);
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK(falso.cuantas() == 1);
  const auto a_los_once = resolutor.buscar("casa.ejemplo", 7700, quien_de(1), ahora + std::chrono::minutes(11));
  REQUIRE(a_los_once.has_value());
  CHECK(a_los_once->size() == 1);
  CHECK(falso.esperar_llamadas(2));
}

TEST_CASE("NombreFallidoSeReintentaAlMinuto") {
  Falso falso;
  Resolutor resolutor(falso.resolver());
  const auto primera = esperar_respuesta(resolutor, "malo.ejemplo", quien_de(1));
  REQUIRE(primera.has_value());
  CHECK(primera->empty());
  REQUIRE(falso.cuantas() == 1);
  const auto ahora = Reloj::now();
  const auto a_los_treinta = resolutor.buscar("malo.ejemplo", 7700, quien_de(1), ahora + std::chrono::seconds(30));
  REQUIRE(a_los_treinta.has_value());
  CHECK(a_los_treinta->empty());
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  CHECK(falso.cuantas() == 1);
  const auto a_los_sesenta_y_uno = resolutor.buscar("malo.ejemplo", 7700, quien_de(1), ahora + std::chrono::seconds(61));
  REQUIRE(a_los_sesenta_y_uno.has_value());
  CHECK(falso.esperar_llamadas(2));
}

TEST_CASE("ColaConTope") {
  Falso falso;
  falso.cerrar();
  Resolutor resolutor(falso.resolver());
  CHECK_FALSE(resolutor.buscar("n0", 7700, quien_de(0), Reloj::now()).has_value());
  REQUIRE(falso.esperar_llamadas(1));
  for (std::uint8_t numero = 1; numero <= 70; ++numero) {
    CHECK_FALSE(resolutor.buscar("n" + std::to_string(numero), 7700, quien_de(numero), Reloj::now()).has_value());
  }
  falso.abrir();
  for (std::uint8_t numero = 0; numero <= 64; ++numero) {
    CHECK(esperar_respuesta(resolutor, "n" + std::to_string(numero), quien_de(numero)).has_value());
  }
  CHECK(falso.cuantas() == 1 + kMaximoNombresEnCola);
  CHECK(falso.veces("n65") == 0);
  CHECK(falso.veces("n70") == 0);
}

TEST_CASE("NombreFijadoSeResuelveConLaColaLlena") {
  Falso falso;
  falso.poner("casa.ejemplo", {ip("203.0.113.9:7700")});
  falso.cerrar();
  Resolutor resolutor(falso.resolver());
  CHECK_FALSE(resolutor.buscar("n0", 7700, quien_de(0), Reloj::now()).has_value());
  REQUIRE(falso.esperar_llamadas(1));
  for (std::uint8_t numero = 1; numero <= 64; ++numero) {
    CHECK_FALSE(resolutor.buscar("n" + std::to_string(numero), 7700, quien_de(numero), Reloj::now()).has_value());
  }
  resolutor.fijar("casa.ejemplo", 7700);
  falso.abrir();
  const auto respuesta = esperar_respuesta(resolutor, "casa.ejemplo", quien_de(200));
  REQUIRE(respuesta.has_value());
  CHECK(respuesta->size() == 1);
  REQUIRE(falso.esperar_llamadas(2));
  std::lock_guard<std::mutex> lock(falso.candado);
  CHECK(falso.llamadas[1] == "casa.ejemplo");
}

TEST_CASE("UnNombreEnColaPorIp") {
  Falso falso;
  falso.cerrar();
  Resolutor resolutor(falso.resolver());
  CHECK_FALSE(resolutor.buscar("n0", 7700, quien_de(1), Reloj::now()).has_value());
  REQUIRE(falso.esperar_llamadas(1));
  CHECK_FALSE(resolutor.buscar("a1", 7700, quien_de(2), Reloj::now()).has_value());
  CHECK_FALSE(resolutor.buscar("a2", 7700, quien_de(2), Reloj::now()).has_value());
  falso.abrir();
  REQUIRE(esperar_respuesta(resolutor, "a1", quien_de(3)).has_value());
  CHECK(falso.veces("a1") == 1);
  CHECK(falso.veces("a2") == 0);
  CHECK(esperar_respuesta(resolutor, "a2", quien_de(2)).has_value());
  CHECK(falso.veces("a2") == 1);
}

TEST_CASE("CerrarConNombreEnCurso") {
  Falso falso;
  falso.cerrar();
  std::thread abre;
  {
    Resolutor resolutor(falso.resolver());
    CHECK_FALSE(resolutor.buscar("n0", 7700, quien_de(1), Reloj::now()).has_value());
    REQUIRE(falso.esperar_llamadas(1));
    CHECK_FALSE(resolutor.buscar("n1", 7700, quien_de(2), Reloj::now()).has_value());
    CHECK_FALSE(resolutor.buscar("n2", 7700, quien_de(3), Reloj::now()).has_value());
    abre = std::thread([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      falso.abrir();
    });
  }
  abre.join();
  CHECK(falso.cuantas() == 1);
}
