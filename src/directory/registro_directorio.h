#pragma once

#include "common/red/red.h"
#include "common/textos.h"
#include "directory/opciones_directorio.h"
#include "relay/registro_relay.h"
#include "server/registro.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <map>
#include <mutex>
#include <string_view>
#include <utility>

namespace ventrik::directorio {
using relay::Instante;

enum class EventoDirectorio {
  arranco,
  anotado,
  listado,
  no_responde,
  dado_de_baja,
  vencido,
  imita_a_otro,
  nombre_de_fabrica,
  lleno,
  demasiados_desde_tu_red,
  demasiado_rapido,
  firma_invalida,
  prueba_de_trabajo_mala,
  ficha_invalida,
  no_permitido,
  bloqueada,
  no_es_tls,
  prueba_de_puerto,
  error_base,
  cerrando,
  buzon_lleno,
  cantidad
};

Clave clave_de(EventoDirectorio evento);

class RegistroDelDirectorio {
 public:
  RegistroDelDirectorio(Idioma idioma, servidor::Registro::Escribir escribir);
  RegistroDelDirectorio(const RegistroDelDirectorio&) = delete;
  RegistroDelDirectorio& operator=(const RegistroDelDirectorio&) = delete;

  void avisar(EventoDirectorio evento, const red::Direccion& ip, Instante ahora);
  void avisar(EventoDirectorio evento, std::string_view detalle = {});
  std::size_t veces(EventoDirectorio evento) const;

 private:
  Idioma idioma_;
  std::mutex candado_;
  std::map<std::pair<int, red::ClaveDeIp>, Instante> silencio_;
  std::array<std::atomic<std::size_t>, static_cast<std::size_t>(EventoDirectorio::cantidad)> veces_{};
  servidor::Registro registro_;
};
}
