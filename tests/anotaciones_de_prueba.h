#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

#include "caminos_de_prueba.h"
#include "common/protocol/lista_del_servidor.h"
#include "directorio_fichas_de_prueba.h"
#include "directorio_vuelta_de_prueba.h"
#include "server/anotaciones.h"
#include "servidor_de_prueba.h"

namespace anotaciones_de_prueba {

inline ventrik::protocolo::RelayConocido directorio_en(std::uint16_t puerto, const ventrik::cifrado::Huella::Bytes& huella) {
  ventrik::protocolo::RelayConocido directorio;
  directorio.nombre = "Directorio de prueba";
  const std::string texto = "127.0.0.1:" + std::to_string(puerto);
  directorio.camino = caminos_de_prueba::camino_ip(texto.c_str());
  directorio.huella = huella;
  return directorio;
}

inline ventrik::protocolo::RelayConocido directorio_de(vuelta_de_prueba::Montaje& montaje) {
  return directorio_en(montaje.directorio.puerto(), montaje.directorio.huella().bytes());
}

inline ventrik::servidor::FichaArmada ficha_por_relay() {
  ventrik::servidor::FichaArmada armada;
  armada.ficha = directorio_de_prueba::anotada_por_relay();
  armada.ficha->relay = directorio_de_prueba::relay_de_ficha_por_ip("203.0.113.9:7703");
  return armada;
}

inline std::uint16_t puerto_cerrado() {
  const auto escucha = ventrik::red::escuchar(ventrik::red::Direccion{prueba::kLocal, 0});
  REQUIRE(escucha.valido());
  const auto donde = ventrik::red::direccion_local(escucha);
  REQUIRE(donde.has_value());
  return donde->puerto;
}

inline ventrik::protocolo::EstadoDeLista estado_de(const ventrik::servidor::AnotacionesEnDirectorios& anotaciones,
                                                    std::size_t indice) {
  const auto estados = anotaciones.estados();
  return indice < estados.size() ? estados[indice].estado : ventrik::protocolo::EstadoDeLista::esperando;
}

inline ventrik::servidor::Instante girar(ventrik::servidor::AnotacionesEnDirectorios& anotaciones,
                                         std::chrono::seconds desvio, std::chrono::milliseconds limite,
                                         const std::function<bool()>& listo) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  ventrik::servidor::Instante ahora = std::chrono::steady_clock::now() + desvio;
  while (!listo() && std::chrono::steady_clock::now() < hasta) {
    ahora = std::chrono::steady_clock::now() + desvio;
    anotaciones.atender(ahora);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return ahora;
}

inline ventrik::servidor::Instante anotar_hasta_pendiente(ventrik::servidor::AnotacionesEnDirectorios& anotaciones,
                                                          const ventrik::cifrado::IdentidadServidor& identidad,
                                                          vuelta_de_prueba::Montaje& montaje) {
  anotaciones.poner({directorio_de(montaje)}, identidad, std::chrono::steady_clock::now());
  anotaciones.poner_ficha(ficha_por_relay());
  return girar(anotaciones, std::chrono::seconds(0), std::chrono::seconds(10), [&] {
    return estado_de(anotaciones, 0) == ventrik::protocolo::EstadoDeLista::pendiente;
  });
}

}
