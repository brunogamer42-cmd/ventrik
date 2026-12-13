#pragma once

#include "common/cifrado/identidad.h"
#include "common/cifrado/tls.h"
#include "common/red/red.h"
#include "directory/base_directorio.h"
#include "directory/buzon.h"
#include "directory/comprobaciones.h"
#include "directory/consultas_directorio.h"
#include "directory/libro.h"
#include "directory/opciones_directorio.h"
#include "directory/registro_directorio.h"
#include "directory/resolutor.h"
#include "directory/topes_directorio.h"
#include "relay/filtros.h"
#include "relay/listos.h"
#include "relay/prueba.h"
#include "server/proteccion.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace ventrik::directorio {
using Redes = std::function<std::vector<red::Subred>()>;

void juntar_nombres(std::vector<NombreConocido>& cola, std::vector<NombreConocido> nuevos, std::size_t tope);

class Directorio {
 public:
  Directorio(cifrado::IdentidadServidor& identidad, OpcionesDirectorio opciones, BaseDirectorio* base,
             RegistroDelDirectorio& registro, Resolver resolver = red::resolver, Redes redes = relay::redes_propias);
  ~Directorio();
  Directorio(const Directorio&) = delete;
  Directorio& operator=(const Directorio&) = delete;

  bool escuchar();
  std::uint16_t puerto() const;
  const cifrado::Huella& huella() const { return identidad_.huella(); }
  const red::Despertador& despertador() const { return despertador_; }
  void poner_consola(std::shared_ptr<ColaDeConsola> consola) { consola_ = consola; }
  const Libro& libro() const { return libro_; }
  std::size_t consultas() const { return consultas_.size(); }
  void correr(const std::atomic<bool>& seguir);
  void una_vuelta(std::chrono::milliseconds espera_maxima);
  std::chrono::milliseconds proximo_despertar(Instante ahora) const;

  void armar(relay::Listos& listos, Instante ahora) const;
  void aceptar(const relay::Listos& listos, Instante ahora);
  void avanzar_consultas(const relay::Listos& listos, Instante ahora);
  void atender_udp(const relay::Listos& listos, Instante ahora);
  void empezar_comprobaciones(Instante ahora);
  void avanzar_comprobaciones(const relay::Listos& listos, Instante ahora);
  void vencer(Instante ahora);
  void guardar_nombres(Instante ahora);
  void avanzar_pruebas(Instante ahora);
  void rehacer_redes(Instante ahora, bool a_pedido);

 private:
  DondeEstoy donde(Instante ahora);
  ContextoDirectorio contexto(Instante ahora);
  void cerrar_consulta(std::size_t indice);
  bool ceder_lugar(FaltaDeLugar falta, Instante ahora);

  cifrado::IdentidadServidor& identidad_;
  OpcionesDirectorio opciones_;
  BaseDirectorio* base_;
  RegistroDelDirectorio& registro_;
  std::unique_ptr<cifrado::ConfigTls> config_;
  red::Socket escucha_;
  red::Socket udp_;
  red::Socket udp6_;
  red::Despertador despertador_;
  servidor::Proteccion proteccion_;
  Libro libro_;
  TopesDeLista listas_;
  TopesDeConsultas topes_de_consultas_;
  Buzon buzon_;
  relay::PruebasDePuerto pruebas_;
  Comprobaciones comprobaciones_;
  Redes buscar_redes_;
  std::vector<red::Subred> redes_;
  Instante redes_desde_{};
  std::vector<std::unique_ptr<ConsultaDirectorio>> consultas_;
  std::vector<NombreConocido> nombres_por_guardar_;
  std::unique_ptr<relay::Listos> listos_;
  std::uint32_t siguiente_id_ = 1;
  Instante aceptar_desde_{};
  Instante guardar_desde_{};
  Instante limpiar_nombres_{};
  Resolutor resolutor_;
  std::shared_ptr<ColaDeConsola> consola_;
};
}
