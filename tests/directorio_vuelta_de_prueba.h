#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/mensajes.h"
#include "common/textos.h"
#include "common/version.h"
#include "directory/directorio.h"
#include "directorio_fichas_de_prueba.h"
#include "relay_de_prueba.h"
#include "relay_falso_de_prueba.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace vuelta_de_prueba {

namespace dir = ventrik::directorio;
namespace protocolo = ventrik::protocolo;
namespace red = ventrik::red;
using ventrik::cifrado::Clave;
using ventrik::cifrado::Huella;

struct HolaEnvuelto {
  static constexpr protocolo::TipoMensaje kTipo = protocolo::TipoMensaje::hola;
  protocolo::Hola hola;
};

inline void escribir(protocolo::Escritor& escritor, const HolaEnvuelto& mensaje) {
  protocolo::escribir(escritor, mensaje.hola);
}

inline HolaEnvuelto hola_del_programa() {
  HolaEnvuelto mensaje;
  mensaje.hola.protocolo_minimo = ventrik::protocolo::kProtocoloMinimoDelDirectorio;
  mensaje.hola.protocolo_maximo = ventrik::protocolo::kProtocoloMinimoDelDirectorio;
  mensaje.hola.programa = ventrik::kVersionPrograma;
  return mensaje;
}

inline protocolo::RelayDesafio saludar(prueba::ConsultaDePrueba& consulta) {
  consulta.mandar(hola_del_programa());
  const auto desafio = consulta.esperar<protocolo::RelayDesafio>();
  REQUIRE(desafio.has_value());
  return *desafio;
}

inline dir::OpcionesDirectorio opciones_de_prueba() {
  dir::OpcionesDirectorio opciones;
  opciones.escuchar = red::Direccion{prueba::kLocal, 0};
  opciones.sin_lista_al_arrancar = std::chrono::seconds(0);
  opciones.fichas_por_ip = 1000;
  opciones.fichas_por_red = 1000;
  opciones.fichas_por_relay = 1000;
  opciones.pendientes_por_relay = 1000;
  opciones.pendientes_por_relay_por_ip = 1000;
  opciones.pendientes_en_total = 100000;
  opciones.bytes_de_pendientes = 100000000;
  opciones.nuevas_por_ip_por_minuto = 1000000000;
  opciones.nuevas_por_segundo = 1000000000;
  opciones.consultas_por_ip = 64;
  opciones.consultas_por_bloque = 64;
  opciones.listas_por_ip = 1000;
  opciones.entre_conexiones_por_destino = std::chrono::seconds(0);
  opciones.cortes_por_clase_por_minuto = 1000;
  opciones.comprobaciones_por_destino = 32;
  opciones.proteccion = ventrik::servidor::OpcionesProteccion{200, 200, 400, 400, 1000};
  return opciones;
}

inline std::vector<red::Direccion> sin_nombres(std::string_view, std::uint16_t) { return {}; }

inline std::vector<red::Direccion> casa_publica(std::string_view, std::uint16_t puerto) {
  auto direccion = caminos_de_prueba::camino_ip("203.0.113.9:7700").direccion;
  direccion.puerto = puerto;
  return {direccion};
}

inline std::vector<red::Subred> sin_redes() { return {}; }

struct Montaje {
  explicit Montaje(dir::OpcionesDirectorio opciones = opciones_de_prueba(), dir::Resolver resolver = sin_nombres)
      : identidad(prueba::identidad_nueva()),
        directorio(identidad, std::move(opciones), nullptr, registro, std::move(resolver), sin_redes) {
    REQUIRE(directorio.escuchar());
  }
  Montaje(const Montaje&) = delete;
  Montaje& operator=(const Montaje&) = delete;
  ventrik::cifrado::IdentidadServidor identidad;
  dir::RegistroDelDirectorio registro{ventrik::elegir_idioma("es"), [](const std::string&) {}};
  dir::Directorio directorio;
};

struct Servidor {
  std::shared_ptr<const Clave> clave;
  Huella huella;
};

inline Servidor servidor_nuevo() {
  auto nueva = Clave::crear_nueva();
  REQUIRE(nueva.has_value());
  auto clave = std::make_shared<const Clave>(std::move(*nueva));
  const auto huella = ventrik::cifrado::huella_de_publica(clave->publica());
  REQUIRE(huella.has_value());
  return Servidor{clave, *huella};
}

inline std::string nombre_numero(std::size_t n) {
  std::string nombre = "Sala ";
  nombre.push_back(static_cast<char>('a' + (n / 26) % 26));
  nombre.push_back(static_cast<char>('a' + n % 26));
  return nombre;
}

inline protocolo::FichaAnotada ficha_por_relay(const relay_falso::RelayFalsoDeComprobacion& relay_falso,
                                                const std::string& nombre) {
  protocolo::FichaAnotada anotada = directorio_de_prueba::anotada_por_relay();
  anotada.ficha.nombre = nombre;
  protocolo::RelayDeFicha relay;
  const std::string texto = "203.0.113.7:" + std::to_string(relay_falso.puerto());
  relay.camino = caminos_de_prueba::camino_ip(texto.c_str());
  relay.huella = relay_falso.huella();
  anotada.relay = relay;
  anotada.puerto = 0;
  anotada.ms_al_relay = 42;
  return anotada;
}

inline protocolo::FichaAnotada ficha_grande_por_relay(const relay_falso::RelayFalsoDeComprobacion& relay_falso,
                                                       const std::string& nombre) {
  protocolo::FichaAnotada anotada = ficha_por_relay(relay_falso, nombre);
  anotada.ficha = directorio_de_prueba::ficha_maxima();
  anotada.ficha.nombre = nombre;
  return anotada;
}

inline dir::OpcionesDirectorio opciones_con_relay_falso(const relay_falso::RelayFalsoDeComprobacion& relay_falso) {
  dir::OpcionesDirectorio opciones = opciones_de_prueba();
  protocolo::EnlaceDeRelay enlace;
  const std::string texto = "203.0.113.7:" + std::to_string(relay_falso.puerto());
  enlace.camino = caminos_de_prueba::camino_ip(texto.c_str());
  enlace.huella = relay_falso.huella();
  opciones.relays_propios.push_back(enlace);
  return opciones;
}

inline protocolo::DirectorioAnotar anotacion(const Servidor& servidor, const Huella& huella_del_directorio,
                                             const std::array<std::uint8_t, 32>& desafio,
                                             const protocolo::FichaAnotada& ficha) {
  protocolo::DirectorioAnotar mensaje;
  mensaje.clave = servidor.clave->publica();
  const auto firma = servidor.clave->firmar(
      protocolo::lo_que_se_firma(protocolo::kEtiquetaDirectorio, huella_del_directorio.bytes(), desafio));
  REQUIRE(firma.has_value());
  mensaje.firma = *firma;
  mensaje.prueba_de_trabajo = 0;
  mensaje.ficha = ficha;
  return mensaje;
}

inline protocolo::DirectorioAnotado anotar_en(std::uint16_t puerto, const Huella& huella_del_directorio,
                                              const Servidor& servidor, const protocolo::FichaAnotada& ficha) {
  prueba::ConsultaDePrueba consulta(puerto, huella_del_directorio);
  const auto desafio = saludar(consulta);
  REQUIRE(desafio.dificultad == 0);
  consulta.mandar(anotacion(servidor, huella_del_directorio, desafio.desafio, ficha));
  const auto anotado = consulta.esperar<protocolo::DirectorioAnotado>();
  REQUIRE(anotado.has_value());
  return *anotado;
}

template <bool ConComprobaciones>
void una_ronda(dir::Directorio& directorio, ventrik::relay::Listos& listos) {
  directorio.armar(listos, dir::Reloj::now());
  ventrik::relay::esperar(listos, std::chrono::milliseconds(50));
  const auto ahora = dir::Reloj::now();
  if (ventrik::relay::para_leer(listos, directorio.despertador().socket())) {
    directorio.despertador().vaciar();
  }
  directorio.aceptar(listos, ahora);
  directorio.avanzar_consultas(listos, ahora);
  directorio.atender_udp(listos, ahora);
  directorio.avanzar_pruebas(ahora);
  if constexpr (ConComprobaciones) {
    directorio.avanzar_comprobaciones(listos, ahora);
    directorio.empezar_comprobaciones(ahora);
  }
}

template <bool ConComprobaciones>
bool bombear_hasta(dir::Directorio& directorio, const std::function<bool()>& listo,
                   std::chrono::milliseconds limite = std::chrono::seconds(3)) {
  const auto listos = std::make_unique<ventrik::relay::Listos>();
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (!listo() && std::chrono::steady_clock::now() < hasta) {
    una_ronda<ConComprobaciones>(directorio, *listos);
  }
  return listo();
}

template <bool ConComprobaciones>
class Bombeo {
 public:
  explicit Bombeo(dir::Directorio& directorio)
      : directorio_(directorio), listos_(std::make_unique<ventrik::relay::Listos>()) {}
  ~Bombeo() { parar(); }
  Bombeo(const Bombeo&) = delete;
  Bombeo& operator=(const Bombeo&) = delete;

  void parar() {
    if (!hilo_.joinable()) {
      return;
    }
    seguir_ = false;
    directorio_.despertador().despertar();
    hilo_.join();
  }

 private:
  void correr() {
    while (seguir_) {
      una_ronda<ConComprobaciones>(directorio_, *listos_);
    }
  }

  dir::Directorio& directorio_;
  std::unique_ptr<ventrik::relay::Listos> listos_;
  std::atomic<bool> seguir_{true};
  std::thread hilo_{[this] { correr(); }};
};

}
