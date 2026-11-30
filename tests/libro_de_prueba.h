#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>

#include "caminos_de_prueba.h"
#include "directorio_fichas_de_prueba.h"
#include "common/protocol/directorio_mensajes.h"
#include "directory/libro.h"
#include "directory/opciones_directorio.h"
#include <doctest/doctest.h>

namespace libro_de_prueba {

using ventrik::directorio::Anotada;
using ventrik::directorio::Eleccion;
using ventrik::directorio::Huella;
using ventrik::directorio::Instante;
using ventrik::directorio::Libro;
using ventrik::directorio::OpcionesDirectorio;
using ventrik::directorio::Respuesta;
using ventrik::protocolo::DirectorioAnotado;
using ventrik::protocolo::DirectorioAnotar;
using ventrik::protocolo::DirectorioNegado;
using ventrik::protocolo::EstadoDeAnotacion;
using ventrik::protocolo::MotivoDirectorio;
using ventrik::protocolo::RelayDeFicha;

inline Instante inicio() { return Instante{} + std::chrono::hours(10); }

inline Instante en(long long segundos) { return inicio() + std::chrono::seconds(segundos); }

inline OpcionesDirectorio opciones_amplias() {
  OpcionesDirectorio opciones;
  opciones.fichas_por_ip = 1000;
  opciones.fichas_por_red = 1000;
  opciones.fichas_por_relay = 1000;
  opciones.pendientes_por_relay = 1000;
  opciones.pendientes_por_relay_por_ip = 1000;
  opciones.pendientes_en_total = 100000;
  opciones.bytes_de_pendientes = 100000000;
  opciones.nuevas_por_ip_por_minuto = 1000000000;
  opciones.nuevas_por_segundo = 1000000000;
  opciones.sin_lista_al_arrancar = std::chrono::seconds(0);
  return opciones;
}

struct Banco {
  explicit Banco(OpcionesDirectorio otras = opciones_amplias()) : opciones(std::move(otras)), libro(opciones, inicio()) {}
  Banco(const Banco&) = delete;
  Banco& operator=(const Banco&) = delete;
  OpcionesDirectorio opciones;
  Libro libro;
};

inline Huella huella(int n) { return caminos_de_prueba::huella_de(static_cast<std::uint8_t>(n)); }

inline DirectorioAnotar pedido_directo(const std::string& nombre = "Servidor", std::uint16_t puerto = 7700) {
  DirectorioAnotar pedido;
  pedido.ficha = directorio_de_prueba::anotada_directa();
  pedido.ficha.ficha.nombre = nombre;
  pedido.ficha.puerto = puerto;
  return pedido;
}

inline RelayDeFicha relay_por_ip(const char* direccion, int semilla = 100) {
  RelayDeFicha relay;
  relay.camino = caminos_de_prueba::camino_ip(direccion);
  relay.huella = huella(semilla);
  return relay;
}

inline DirectorioAnotar pedido_por_relay(const RelayDeFicha& relay, const std::string& nombre = "Servidor") {
  DirectorioAnotar pedido;
  pedido.ficha = directorio_de_prueba::anotada_por_relay();
  pedido.ficha.ficha.nombre = nombre;
  pedido.ficha.relay = relay;
  return pedido;
}

inline Eleccion eleccion_directa(const char* publica) {
  Eleccion eleccion;
  eleccion.directo = caminos_de_prueba::ip(publica);
  eleccion.para_comprobar = caminos_de_prueba::camino_ip(publica);
  return eleccion;
}

inline Eleccion eleccion_por_relay(const RelayDeFicha& relay) {
  Eleccion eleccion;
  eleccion.relay = relay;
  eleccion.para_comprobar = relay.camino;
  eleccion.por_relay = true;
  return eleccion;
}

inline const DirectorioAnotado* anotado(const Respuesta& respuesta) { return std::get_if<DirectorioAnotado>(&respuesta); }

inline const DirectorioNegado* negado(const Respuesta& respuesta) { return std::get_if<DirectorioNegado>(&respuesta); }

inline Respuesta anotar_directa(Libro& libro, int n, const char* origen, const char* publica, Instante ahora,
                                const std::string& nombre = "Servidor") {
  const auto lugar = caminos_de_prueba::ip(origen);
  return libro.anotar(pedido_directo(nombre, caminos_de_prueba::ip(publica).puerto), huella(n), lugar, 12,
                      eleccion_directa(publica), ahora);
}

inline Respuesta anotar_por_relay(Libro& libro, int n, const char* origen, const RelayDeFicha& relay, Instante ahora,
                                  const std::string& nombre = "Servidor") {
  return libro.anotar(pedido_por_relay(relay, nombre), huella(n), caminos_de_prueba::ip(origen), 12,
                      eleccion_por_relay(relay), ahora);
}

}
