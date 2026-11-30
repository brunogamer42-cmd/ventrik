#include "directory/directorio.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ventrik::directorio {

void juntar_nombres(std::vector<NombreConocido>& cola, std::vector<NombreConocido> nuevos, std::size_t tope) {
  for (auto& nombre : nuevos) {
    if (cola.size() >= tope) break;
    cola.push_back(std::move(nombre));
  }
}

void Directorio::vencer(Instante ahora) {
  const auto vencidas = libro_.vencer(ahora);
  for (std::size_t i = 0; i < vencidas.size(); ++i)
    registro_.avisar(EventoDirectorio::vencido);
}

void Directorio::guardar_nombres(Instante ahora) {
  juntar_nombres(nombres_por_guardar_, libro_.soltar_nombres(), opciones_.nombres_por_guardar);
  if (!nombres_por_guardar_.empty() && ahora >= guardar_desde_) {
    if (base_ != nullptr) {
      const auto ms = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
      if (!base_->anotar_nombres(nombres_por_guardar_, ms))
        registro_.avisar(EventoDirectorio::error_base);
    }
    nombres_por_guardar_.clear();
    guardar_desde_ = ahora + std::chrono::seconds(1);
  }
  if (ahora >= limpiar_nombres_) {
    if (base_ != nullptr) {
      const auto ms = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
      base_->borrar_nombres_viejos(ms);
    }
    rehacer_redes(ahora, false);
    limpiar_nombres_ = ahora + std::chrono::hours(24);
  }
}

void Directorio::avanzar_pruebas(Instante ahora) {
  if (pruebas_.cuantas() == 0) return;
  for (const auto& terminada : pruebas_.avanzar(udp_, udp6_, ahora)) {
    const auto it = std::find_if(consultas_.begin(), consultas_.end(), [&](const std::unique_ptr<ConsultaDirectorio>& c) {
      return c && c->id == terminada.consulta;
    });
    if (it == consultas_.end() || !*it) continue;
    auto& conexion = (*it)->conexion;
    if (conexion.cortada()) continue;
    conexion.mandar(terminada.resultado);
    conexion.despedir();
    registro_.avisar(EventoDirectorio::prueba_de_puerto, conexion.origen(), ahora);
  }
}

}
