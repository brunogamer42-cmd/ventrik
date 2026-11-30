#include "directory/directorio.h"

#include "common/protocol/pedidos.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gsl/gsl>

namespace ventrik::directorio {

void Directorio::avanzar_consultas(const relay::Listos& listos, Instante ahora) {
  auto contexto = this->contexto(ahora);
  std::vector<protocolo::Marco> marcos;
  std::size_t i = 0;
  while (i < consultas_.size()) {
    auto& c = *consultas_[i];
    if (!c.conexion.cortada() &&
        (relay::para_leer(listos, c.conexion.socket()) ||
         relay::para_escribir(listos, c.conexion.socket()) ||
         c.conexion.datos_guardados())) {
      marcos.clear();
      const auto avance = c.conexion.avanzar(ahora, marcos);
      if (avance == relay::ConexionDeConsulta::Avance::cortar && !c.conexion.cifrada()) {
        registro_.avisar(EventoDirectorio::no_es_tls, c.conexion.origen(), ahora);
        contar_falla(contexto, c.conexion.origen(), ahora);
      }
      for (const auto& marco : marcos) {
        if (c.conexion.cortada()) {
          break;
        }
        atender(c, marco, contexto, ahora);
      }
    }
    if (c.conexion.por_enviar().size() < c.por_enviar_antes) {
      c.ultimo_avance = ahora;
    }
    if (c.foto) {
      seguir_lista(c);
      c.por_enviar_antes = c.conexion.por_enviar().size();
    }
    if (!c.conexion.cortada() && c.foto && (ahora - c.ultimo_avance >= opciones_.sin_avance_en_lista)) {
      c.conexion.cortar();
    }
    if (!c.conexion.cortada() && ahora >= c.conexion.limite()) {
      if (!c.conexion.cifrada()) {
        registro_.avisar(EventoDirectorio::no_es_tls, c.conexion.origen(), ahora);
        contar_falla(contexto, c.conexion.origen(), ahora);
      }
      c.conexion.cortar();
    }
    if (c.conexion.cortada()) {
      cerrar_consulta(i);
    } else {
      ++i;
    }
  }
  if (contexto.pedir_redes) {
    rehacer_redes(ahora, true);
  }
}

void Directorio::atender_udp(const relay::Listos& listos, Instante) {
  if (!relay::para_leer(listos, udp_)) {
    return;
  }
  std::array<std::uint8_t, protocolo::kMaximoDatagrama> datagrama{};
  for (std::size_t n = 0; n < 64; ++n) {
    auto recibido = red::recibir_de(udp_, datagrama);
    if (!recibido) {
      break;
    }
    if (pruebas_.cuantas() > 0) {
      pruebas_.eco_udp(recibido->origen, gsl::span<const std::uint8_t>(datagrama.data(), recibido->largo));
    }
  }
}

}
