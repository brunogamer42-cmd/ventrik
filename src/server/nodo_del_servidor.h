#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/cifrado/tls.h"
#include "common/protocol/caminos.h"
#include "common/protocol/intercambio_nodo.h"
#include "common/protocol/libreta_nodos.h"
#include "common/protocol/lista_de_nodo.h"
#include "common/red/red.h"
#include "relay/consulta.h"
#include "server/lista_publica.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

struct OpcionesDeNodo {
  std::vector<protocolo::RelayConocido> puertas;
  std::chrono::milliseconds cada{300000};
  std::size_t a_la_vez = 4;
  std::size_t a_la_vez_por_ip = 1;
  double intercambios_por_ip = 2;
  std::chrono::seconds ventana_por_ip{600};
  double intercambios_por_minuto = 20;
  std::size_t subida_por_minuto = 2097152;
  protocolo::TopesDeIntercambio intercambio;
  protocolo::ComprobadorDeNodo comprobador;
};

struct SalidaElegida {
  cifrado::Huella::Bytes huella{};
  red::Direccion direccion;
};

enum class HolaDeNodo : std::uint8_t { atendido, negar, cerrar, falla };

enum class PasoDeNodo : std::uint8_t { sigue, listo, cortar, falla };

constexpr std::size_t kMaximoCuerpoSaludoDeNodo = 526;

inline std::optional<SalidaElegida> siguiente_de_la_rueda(const std::vector<protocolo::RelayConocido>& puertas,
                                                          const protocolo::LibretaDeNodos& libreta,
                                                          std::size_t& rueda) {
  const std::size_t total = puertas.size() + libreta.activos.size();
  for (std::size_t paso = 0; paso < total; ++paso) {
    const std::size_t cual = (rueda + paso) % total;
    SalidaElegida salida;
    if (cual < puertas.size()) {
      const auto& puerta = puertas[cual];
      if (puerta.camino.tipo == protocolo::TipoDeCamino::nombre) {
        continue;
      }
      salida.huella = puerta.huella;
      salida.direccion = puerta.camino.direccion;
    } else {
      const auto& nodo = libreta.activos[cual - puertas.size()];
      salida.huella = nodo.id;
      salida.direccion = nodo.direccion;
    }
    if (salida.huella == libreta.propia) {
      continue;
    }
    rueda = cual + 1;
    return salida;
  }
  return std::nullopt;
}

inline void al_terminar_salida(protocolo::LibretaDeNodos& libreta, const SalidaElegida& salida, bool contesto,
                               std::uint64_t fecha) {
  if (contesto) {
    protocolo::anotar_nodo(libreta, salida.huella, salida.direccion, fecha);
  } else {
    protocolo::anotar_fallo(libreta, salida.huella);
  }
}

inline std::uint64_t fecha_de_nodo() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

class NodoDelServidor {
 public:
  NodoDelServidor(const cifrado::Huella::Bytes& propia, OpcionesDeNodo opciones);
  NodoDelServidor(const NodoDelServidor&) = delete;
  NodoDelServidor& operator=(const NodoDelServidor&) = delete;

  HolaDeNodo atender_hola(std::uint32_t id, const red::Direccion& origen, gsl::span<const std::uint8_t> cuerpo,
                          bool es_nodo, std::uint64_t fecha, Instante ahora, std::vector<std::uint8_t>& salida);
  PasoDeNodo recibir(std::uint32_t id, std::uint16_t tipo, gsl::span<const std::uint8_t> cuerpo, std::uint64_t fecha,
                     Instante ahora, std::vector<std::uint8_t>& salida);
  bool sigue(std::uint32_t id, Instante ahora);
  void soltar(std::uint32_t id);
  void atender(bool es_nodo, std::uint64_t fecha, Instante ahora);
  const red::Socket* socket_de_salida() const;
  bool salida_quiere_escribir() const;
  std::size_t entrantes() const { return entrantes_.size(); }
  bool saliendo() const { return destino_.has_value(); }
  const protocolo::ListaDeNodo& lista() const { return lista_; }
  const protocolo::LibretaDeNodos& libreta() const { return libreta_; }

 private:
  struct Entrante {
    std::unique_ptr<protocolo::IntercambioDeNodo> intercambio;
    IpDeTope ip{};
  };

  bool subir(std::size_t bytes, Instante ahora);
  bool armar(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora, std::vector<std::uint8_t>& salida);
  bool mandar_salida(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora);
  void seguir_salida(std::uint64_t fecha, Instante ahora);
  void terminar_salida(std::uint64_t fecha);
  void vaciar();

  OpcionesDeNodo opciones_;
  protocolo::ListaDeNodo lista_;
  protocolo::LibretaDeNodos libreta_;
  TopePorIp tope_;
  std::map<std::uint32_t, Entrante> entrantes_;
  std::unique_ptr<cifrado::ConfigTls> tls_;
  std::optional<SalidaElegida> destino_;
  red::Socket conectando_;
  std::unique_ptr<relay::ConexionDeConsulta> consulta_;
  std::unique_ptr<protocolo::IntercambioDeNodo> saliente_;
  bool contesto_ = false;
  Instante salida_desde_{};
  Instante proxima_salida_{};
  std::size_t rueda_ = 0;
  Instante ventana_{};
  std::size_t subido_ = 0;
};

}
