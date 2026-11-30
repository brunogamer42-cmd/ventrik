#pragma once

#include "common/protocol/directorio_fichas.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/red/red.h"
#include "directory/base_directorio.h"
#include "directory/libro_piezas.h"
#include "directory/opciones_directorio.h"
#include "directory/topes_directorio.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace ventrik::directorio {
class Libro {
 public:
  Libro(const OpcionesDirectorio& opciones, Instante arranque);
  std::uint8_t dificultad(Instante ahora) const;
  Instante sin_lista_hasta() const;
  bool es_renovacion(const Huella& huella, const red::Direccion& origen, const protocolo::FichaAnotada& ficha) const;
  Respuesta anotar(const protocolo::DirectorioAnotar& pedido, const Huella& huella, const red::Direccion& origen,
                   std::uint16_t version, const Eleccion& eleccion, Instante ahora);
  bool dar_de_baja(const Huella& huella);
  std::vector<PorComprobar> por_comprobar(Instante ahora, std::size_t cuantos);
  void esperar(const Huella& huella, Instante cuando);
  bool esperar_nombre(const Huella& huella, Instante ahora);
  TrasComprobar comprobada(const Huella& huella, bool bien, Instante ahora);
  TrasComprobar comprobada_de(const Huella& huella, bool bien, Instante ahora, std::uint64_t vuelta);
  std::vector<NombreConocido> soltar_nombres();
  std::vector<Huella> vencer(Instante ahora);
  std::optional<Instante> proximo_vencimiento() const;
  std::optional<Instante> proxima_comprobacion() const;
  std::shared_ptr<const Foto> foto(Instante ahora, std::uint64_t ms_de_pared);
  std::size_t cuantas() const;
  std::size_t listadas() const;
  const Llenado& llenado() const;
  bool tiene_ip(const red::Direccion& origen) const;
  const Anotada* buscar(const Huella& huella) const;

 private:
  void sacar(std::map<Huella, Anotada>::iterator cual);
  void poner_plazos(const Huella& huella, const Anotada& anotada);
  void quitar_plazos(const Huella& huella, const Anotada& anotada);
  void sumar_llenado(const Anotada& anotada, bool mas);
  void anotar_nombre(Anotada& anotada, Instante ahora);

  const OpcionesDirectorio& opciones_;
  Instante sin_lista_hasta_;
  std::map<Huella, Anotada> fichas_;
  std::set<std::pair<Instante, Huella>> por_vencer_;
  std::set<std::pair<Instante, Huella>> por_revisar_;
  std::map<std::pair<red::ClaveDeIp, std::uint16_t>, Huella> propias_;
  std::map<red::ClaveDeIp, std::pair<Instante, std::size_t>> nombres_por_ip_;
  std::vector<NombreConocido> nombres_pendientes_;
  TopesDeFichas topes_;
  Llenado llenado_;
  std::size_t listadas_ = 0;
  std::uint64_t vueltas_ = 0;
  bool cambio_ = true;
  Instante ultima_foto_{};
  std::shared_ptr<const Foto> foto_;
};
}
