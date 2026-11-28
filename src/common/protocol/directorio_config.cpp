#include "common/protocol/directorio_config.h"

#include <algorithm>
#include <set>

#include "common/protocol/directorio_ficha.h"

namespace ventrik::protocolo {

bool es_config_de_lista_valida(const ConfigDeLista& config) {
  if (config.directorios.size() > kMaximoDirectoriosAgregados) return false;
  ConfigDeRed de_red;
  de_red.relays = config.directorios;
  if (!es_config_de_red_valida(de_red)) return false;
  Ficha ficha;
  ficha.nombre = "A";
  ficha.descripcion = config.descripcion;
  ficha.categoria = config.categoria;
  ficha.etiquetas = config.etiquetas;
  ficha.pais = config.pais;
  ficha.ciudad = config.ciudad;
  ficha.reglas = config.reglas;
  return es_ficha_valida(ficha);
}

void escribir_config_de_lista(Escritor& escritor, const ConfigDeLista& config) {
  if (!es_config_de_lista_valida(config)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_booleano(config.aparecer);
  escritor.escribir_booleano(config.oficial);
  escritor.escribir_booleano(config.oficial_local);
  const std::uint8_t cantidad = static_cast<std::uint8_t>(config.directorios.size());
  escritor.escribir_u8(cantidad);
  for (const RelayConocido& directorio : config.directorios) {
    escribir_relay(escritor, directorio);
  }
  escritor.escribir_texto(config.descripcion, kMaximoBytesDescripcion);
  escritor.escribir_u8(static_cast<std::uint8_t>(config.categoria));
  escribir_etiquetas(escritor, config.etiquetas);
  escribir_pais(escritor, config.pais);
  escritor.escribir_texto(config.ciudad, 64);
  escritor.escribir_texto(config.reglas, kMaximoBytesReglas);
}

void leer_config_de_lista(Lector& lector, ConfigDeLista& config) {
  config = ConfigDeLista{};
  config.aparecer = lector.leer_booleano();
  if (!lector.ok()) return;
  config.oficial = lector.leer_booleano();
  if (!lector.ok()) return;
  config.oficial_local = lector.leer_booleano();
  if (!lector.ok()) return;
  const std::uint8_t cantidad = lector.leer_u8();
  if (!lector.ok()) return;
  if (static_cast<std::size_t>(cantidad) > kMaximoDirectoriosAgregados) {
    lector.marcar_error();
    return;
  }
  for (std::uint8_t i = 0; i < cantidad; ++i) {
    RelayConocido directorio;
    leer_relay(lector, directorio);
    if (!lector.ok()) return;
    config.directorios.push_back(directorio);
  }
  config.descripcion = lector.leer_texto(kMaximoBytesDescripcion);
  if (!lector.ok()) return;
  const std::uint8_t categoria = lector.leer_u8();
  if (!lector.ok()) return;
  if (categoria < 1 || categoria > 6) {
    lector.marcar_error();
    return;
  }
  config.categoria = static_cast<Categoria>(categoria);
  leer_etiquetas(lector, config.etiquetas);
  if (!lector.ok()) return;
  leer_pais(lector, config.pais);
  if (!lector.ok()) return;
  config.ciudad = lector.leer_texto(64);
  if (!lector.ok()) return;
  config.reglas = lector.leer_texto(kMaximoBytesReglas);
  if (!lector.ok()) return;
  if (!es_config_de_lista_valida(config)) lector.marcar_error();
}

}
