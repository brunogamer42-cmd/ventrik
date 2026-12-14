#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/lista_de_nodo.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/nodo_mensajes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {

constexpr std::uint64_t kRelojDeNodo = 7200;

struct TopesDeIntercambio {
  std::chrono::seconds total{60};
  std::chrono::seconds quieto{10};
  std::size_t recibidos = 1048576;
  std::size_t mandados = 1048576;
};

struct MarcoDeNodo {
  TipoMensaje tipo = TipoMensaje::nodo_listo;
  std::vector<std::uint8_t> cuerpo;
};

enum class CorteDeNodo : std::uint8_t {
  ninguno,
  protocolo,
  reloj,
  mal_hecho,
  fuera_de_orden,
  no_pedido,
  bytes,
  tiempo,
  quieto
};

inline bool reloj_de_nodo_cerca(std::uint64_t suyo, std::uint64_t mio) {
  return (suyo > mio ? suyo - mio : mio - suyo) <= kRelojDeNodo;
}

class IntercambioDeNodo {
 public:
  IntercambioDeNodo(ListaDeNodo& lista, const red::Direccion& quien, TopesDeIntercambio topes = {})
      : lista_(&lista), quien_(quien), topes_(topes) {}

  std::vector<MarcoDeNodo> empezar_llamando(std::uint64_t fecha, InstanteDeNodo ahora);
  std::vector<MarcoDeNodo> empezar_atendiendo(const NodoHola& hola, std::uint64_t fecha, InstanteDeNodo ahora);
  std::vector<MarcoDeNodo> recibir(TipoMensaje tipo, gsl::span<const std::uint8_t> cuerpo, std::uint64_t fecha,
                                   InstanteDeNodo ahora);
  bool revisar_plazos(InstanteDeNodo ahora);

  bool terminado() const { return corte_ == CorteDeNodo::ninguno && yo_listo_ && otro_listo_; }
  bool cortado() const { return corte_ != CorteDeNodo::ninguno; }
  CorteDeNodo corte() const { return corte_; }
  std::size_t bytes_recibidos() const { return recibidos_; }
  std::size_t bytes_mandados() const { return mandados_; }

 private:
  void cortar(CorteDeNodo motivo);
  void mandar(std::vector<MarcoDeNodo>& salida, TipoMensaje tipo, Escritor escritor);
  std::uint16_t fichas_comprobadas() const;
  void mandar_indice(std::size_t cajon, std::vector<MarcoDeNodo>& salida);
  void seguir(std::vector<MarcoDeNodo>& salida);
  void al_recibir_cajones(Lector& lector, std::uint64_t fecha, std::vector<MarcoDeNodo>& salida);
  void al_recibir_indice(Lector& lector, std::vector<MarcoDeNodo>& salida);
  void al_recibir_pedido(Lector& lector, std::vector<MarcoDeNodo>& salida);
  void al_recibir_fichas(Lector& lector, std::uint64_t fecha, InstanteDeNodo ahora, std::vector<MarcoDeNodo>& salida);
  void al_recibir_listo(Lector& lector);

  ListaDeNodo* lista_;
  red::Direccion quien_;
  TopesDeIntercambio topes_;
  bool empezado_ = false;
  bool llamando_ = false;
  bool con_cajones_ = false;
  bool yo_listo_ = false;
  bool otro_listo_ = false;
  std::uint64_t mascara_ = 0;
  std::uint64_t indices_recibidos_ = 0;
  std::set<cifrado::Huella::Bytes> mandadas_;
  std::vector<cifrado::Huella::Bytes> por_pedir_;
  std::vector<cifrado::Huella::Bytes> en_vuelo_;
  CorteDeNodo corte_ = CorteDeNodo::ninguno;
  InstanteDeNodo inicio_{};
  InstanteDeNodo ultimo_{};
  std::size_t recibidos_ = 0;
  std::size_t mandados_ = 0;
};

}
