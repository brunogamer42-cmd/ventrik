#include "directory/registro_directorio.h"
#include "relay/filtros.h"
#include "relay/registro_relay.h"

#include <string>
#include <utility>

namespace ventrik::directorio {

Clave clave_de(EventoDirectorio evento) {
  switch (evento) {
    case EventoDirectorio::arranco: return Clave::directorio_evento_arranco;
    case EventoDirectorio::anotado: return Clave::directorio_evento_anotado;
    case EventoDirectorio::listado: return Clave::directorio_evento_listado;
    case EventoDirectorio::no_responde: return Clave::directorio_evento_no_responde;
    case EventoDirectorio::dado_de_baja: return Clave::directorio_evento_dado_de_baja;
    case EventoDirectorio::vencido: return Clave::directorio_evento_vencido;
    case EventoDirectorio::imita_a_otro: return Clave::directorio_evento_imita_a_otro;
    case EventoDirectorio::nombre_de_fabrica: return Clave::directorio_evento_nombre_de_fabrica;
    case EventoDirectorio::lleno: return Clave::directorio_evento_lleno;
    case EventoDirectorio::demasiados_desde_tu_red: return Clave::directorio_evento_demasiados_desde_tu_red;
    case EventoDirectorio::demasiado_rapido: return Clave::directorio_evento_demasiado_rapido;
    case EventoDirectorio::firma_invalida: return Clave::directorio_evento_firma_invalida;
    case EventoDirectorio::prueba_de_trabajo_mala: return Clave::directorio_evento_prueba_de_trabajo_mala;
    case EventoDirectorio::ficha_invalida: return Clave::directorio_evento_ficha_invalida;
    case EventoDirectorio::no_permitido: return Clave::directorio_evento_no_permitido;
    case EventoDirectorio::bloqueada: return Clave::directorio_evento_bloqueada;
    case EventoDirectorio::no_es_tls: return Clave::directorio_evento_no_es_tls;
    case EventoDirectorio::prueba_de_puerto: return Clave::directorio_evento_prueba_de_puerto;
    case EventoDirectorio::error_base: return Clave::directorio_evento_error_base;
    case EventoDirectorio::cerrando: return Clave::directorio_evento_cerrando;
    case EventoDirectorio::buzon_lleno: return Clave::directorio_evento_buzon_lleno;
    default: break;
  }
  return Clave::directorio_evento_cerrando;
}

RegistroDelDirectorio::RegistroDelDirectorio(Idioma idioma, servidor::Registro::Escribir escribir)
    : idioma_(idioma), registro_(std::move(escribir), std::string(texto(idioma, Clave::directorio_avisos_perdidos))) {}

void RegistroDelDirectorio::avisar(EventoDirectorio evento, const red::Direccion& ip, Instante ahora) {
  if (evento >= EventoDirectorio::cantidad) return;
  veces_[static_cast<std::size_t>(evento)].fetch_add(1);
  std::lock_guard<std::mutex> g(candado_);
  const auto llave = std::make_pair(static_cast<int>(evento), relay::bloque_de(ip, 48));
  const auto it = silencio_.find(llave);
  if (it != silencio_.end()) {
    if (ahora - it->second < relay::kSilencioPorIp) return;
  } else if (silencio_.size() >= relay::kMaximoSilencios) {
    for (auto i = silencio_.begin(); i != silencio_.end();) {
      if (ahora - i->second >= relay::kSilencioPorIp) i = silencio_.erase(i);
      else ++i;
    }
    if (silencio_.size() >= relay::kMaximoSilencios) {
      const auto llave_perdidos = std::make_pair(static_cast<int>(EventoDirectorio::cantidad), red::ClaveDeIp{});
      const auto it_perdidos = silencio_.find(llave_perdidos);
      if (it_perdidos == silencio_.end() || ahora - it_perdidos->second >= relay::kSilencioPorIp) {
        silencio_[llave_perdidos] = ahora;
        registro_.agregar(std::string(texto(idioma_, Clave::directorio_avisos_perdidos)) + " " +
                          std::string(texto(idioma_, clave_de(evento))) + " " + red::a_texto(ip));
      }
      return;
    }
  }
  silencio_[llave] = ahora;
  registro_.agregar(std::string(texto(idioma_, clave_de(evento))) + " " + red::a_texto(ip));
}

void RegistroDelDirectorio::avisar(EventoDirectorio evento, std::string_view detalle) {
  if (evento >= EventoDirectorio::cantidad) {
    return;
  }
  veces_[static_cast<std::size_t>(evento)]++;
  std::string linea(texto(idioma_, clave_de(evento)));
  if (!detalle.empty()) {
    linea += " ";
    linea.append(detalle);
  }
  registro_.agregar(std::move(linea));
}

std::size_t RegistroDelDirectorio::veces(EventoDirectorio evento) const {
  if (evento >= EventoDirectorio::cantidad) {
    return 0;
  }
  return veces_[static_cast<std::size_t>(evento)];
}

}
