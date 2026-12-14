#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/ficha_firmada.h"
#include "common/protocol/nodo_mensajes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {

using InstanteDeNodo = std::chrono::steady_clock::time_point;
using ResumenesDeNodo = std::array<std::uint64_t, kCajonesDeNodo>;

struct TopesDeNodo {
  std::size_t fichas = 2000;
  std::size_t por_cajon = kMaximoFichasPorCajon;
  std::size_t por_ip = 4;
  std::size_t por_red = 8;
  std::size_t por_relay = 32;
  std::size_t fallos_recordados = 256;
  std::size_t pendientes_por_red = 256;
  std::size_t comprobaciones_por_red = 8;
  std::size_t comprobaciones_por_minuto = 20;
  std::chrono::seconds espera_de_comprobacion{1800};
};

enum class EstadoDeFicha : std::uint8_t { sin_comprobar, comprobada, fallo };

struct FichaDeNodo {
  FichaFirmada ficha;
  EstadoDeFicha comprobacion = EstadoDeFicha::sin_comprobar;
  red::ClaveDeIp red_de_quien_la_paso{};
  InstanteDeNodo comprobada_en{};
};

struct DestinoDeNodo {
  red::ClaveDeIp ip{};
  std::string nombre;
};

inline bool operator<(const DestinoDeNodo& a, const DestinoDeNodo& b) {
  return std::tie(a.ip, a.nombre) < std::tie(b.ip, b.nombre);
}

inline bool operator==(const DestinoDeNodo& a, const DestinoDeNodo& b) {
  return std::tie(a.ip, a.nombre) == std::tie(b.ip, b.nombre);
}

struct HuellaYFecha {
  cifrado::Huella::Bytes huella{};
  std::uint64_t fecha = 0;
};

struct ListaDeNodo {
  TopesDeNodo topes;
  std::map<cifrado::Huella::Bytes, FichaDeNodo> fichas;
  ResumenesDeNodo resumen{};
  std::array<bool, kCajonesDeNodo> cambio{};
  std::map<DestinoDeNodo, InstanteDeNodo> comprobado_por_ip;
  std::map<DestinoDeNodo, std::vector<InstanteDeNodo>> comprobado_por_red;
  std::deque<InstanteDeNodo> comprobaciones;
};

enum class Admision : std::uint8_t {
  nueva,
  renovada,
  igual_o_vieja,
  lista_llena,
  cajon_lleno,
  tope_por_ip,
  tope_por_red,
  tope_por_relay,
  tope_de_pendientes,
  invalida
};

using ComprobadorDeNodo = std::function<bool(const FichaFirmada&)>;

DestinoDeNodo destino_de(const FichaPublica& publica, bool por_red);
Admision topes_de_ficha(const ListaDeNodo& lista, const FichaPublica& publica);
Admision admitir_ficha(ListaDeNodo& lista, const FichaFirmada& ficha, const red::Direccion& quien_la_paso,
                       std::uint64_t fecha, InstanteDeNodo ahora);
void vencer_fichas(ListaDeNodo& lista, std::uint64_t fecha);
std::size_t comprobar_fichas(ListaDeNodo& lista, const ComprobadorDeNodo& comprobador, InstanteDeNodo ahora);
std::size_t cajon_de(const cifrado::Huella::Bytes& huella);
ResumenesDeNodo resumenes(ListaDeNodo& lista, std::uint64_t fecha);
std::uint64_t cajones_distintos(const ResumenesDeNodo& mios, const ResumenesDeNodo& suyos);
std::vector<HuellaYFecha> indice_de_cajon(const ListaDeNodo& lista, std::size_t cajon);
std::vector<cifrado::Huella::Bytes> que_me_falta(const ListaDeNodo& lista, const std::vector<HuellaYFecha>& indice);
std::vector<FichaFirmada> fichas_pedidas(const ListaDeNodo& lista, const std::vector<cifrado::Huella::Bytes>& huellas);

}
