#include "server/base.h"
#include <utility>
#include <sqlite3.h>
#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_config.h"
#include "server/consulta.h"
namespace ventrik::servidor {
namespace {
constexpr std::pair<const char*, bool protocolo::ConfigDeLista::*> kBooleanasDeLista[] = {
    {"lista_aparecer", &protocolo::ConfigDeLista::aparecer},
    {"lista_oficial", &protocolo::ConfigDeLista::oficial},
    {"lista_oficial_local", &protocolo::ConfigDeLista::oficial_local}};
constexpr const char* kEtiquetasDeLista[] = {"lista_etiqueta_1", "lista_etiqueta_2", "lista_etiqueta_3"};
}

LecturaDeLista Base::leer_config_de_lista() {
  if (!es_su_hilo()) return LecturaDeLista{};
  protocolo::ConfigDeLista leida;
  int paso = 0;
  {
    Consulta consulta(base_,
                      "SELECT clave, valor FROM config WHERE clave IN ('lista_aparecer', 'lista_oficial',"
                      " 'lista_oficial_local', 'lista_categoria')");
    while ((paso = consulta.paso()) == SQLITE_ROW) {
      const std::string clave = consulta.columna_texto(0);
      const std::int64_t valor = consulta.columna_entero(1);
      if (clave == "lista_categoria") {
        if (valor < 1 || valor > 6) return LecturaDeLista{};
        leida.categoria = static_cast<protocolo::Categoria>(valor);
      } else {
        if (valor != 0 && valor != 1) return LecturaDeLista{};
        for (const auto& kv : kBooleanasDeLista) if (clave == kv.first) leida.*kv.second = valor == 1;
      }
    }
    if (paso != SQLITE_DONE) return LecturaDeLista{};
  }
  {
    Consulta consulta(base_,
                      "SELECT clave, valor FROM textos WHERE clave IN ('lista_descripcion', 'lista_etiqueta_1',"
                      " 'lista_etiqueta_2', 'lista_etiqueta_3', 'lista_pais', 'lista_ciudad', 'lista_reglas')");
    std::string etiqueta_1, etiqueta_2, etiqueta_3;
    while ((paso = consulta.paso()) == SQLITE_ROW) {
      const std::string clave = consulta.columna_texto(0);
      const std::string valor = consulta.columna_texto(1);
      if (clave == "lista_descripcion") leida.descripcion = valor;
      else if (clave == "lista_pais") leida.pais = valor;
      else if (clave == "lista_ciudad") leida.ciudad = valor;
      else if (clave == "lista_reglas") leida.reglas = valor;
      else if (clave == "lista_etiqueta_1") etiqueta_1 = valor;
      else if (clave == "lista_etiqueta_2") etiqueta_2 = valor;
      else if (clave == "lista_etiqueta_3") etiqueta_3 = valor;
    }
    if (paso != SQLITE_DONE) return LecturaDeLista{};
    if (!etiqueta_1.empty()) leida.etiquetas.push_back(std::move(etiqueta_1));
    if (!etiqueta_2.empty()) leida.etiquetas.push_back(std::move(etiqueta_2));
    if (!etiqueta_3.empty()) leida.etiquetas.push_back(std::move(etiqueta_3));
  }
  {
    Consulta consulta(base_, "SELECT directorio FROM directorios ORDER BY orden LIMIT ?1");
    consulta.entero(1, static_cast<std::int64_t>(protocolo::kMaximoDirectoriosAgregados) + 1);
    while ((paso = consulta.paso()) == SQLITE_ROW) {
      protocolo::Lector lector(consulta.columna_blob(0));
      protocolo::RelayConocido directorio;
      protocolo::leer_relay(lector, directorio);
      if (!lector.ok() || !lector.terminado()) return LecturaDeLista{};
      leida.directorios.push_back(std::move(directorio));
    }
    if (paso != SQLITE_DONE) return LecturaDeLista{};
  }
  if (!protocolo::es_config_de_lista_valida(leida)) return LecturaDeLista{};
  return leida;
}

bool Base::guardar_config_de_lista(const protocolo::ConfigDeLista& config) {
  if (!es_su_hilo() || !protocolo::es_config_de_lista_valida(config) || !correr(Sentencia::marcar)) return false;
  bool bien = true;
  for (const auto& kv : kBooleanasDeLista) {
    Consulta consulta(base_, "INSERT OR REPLACE INTO config(clave, valor) VALUES (?1, ?2)");
    consulta.texto(1, kv.first).entero(2, config.*kv.second ? 1 : 0);
    bien = consulta.paso() == SQLITE_DONE && bien;
  }
  {
    Consulta consulta(base_, "INSERT OR REPLACE INTO config(clave, valor) VALUES (?1, ?2)");
    consulta.texto(1, "lista_categoria").entero(2, static_cast<std::int64_t>(config.categoria));
    bien = consulta.paso() == SQLITE_DONE && bien;
  }
  bien = guardar_texto("lista_descripcion", config.descripcion) && bien;
  bien = guardar_texto("lista_pais", config.pais) && bien;
  bien = guardar_texto("lista_ciudad", config.ciudad) && bien;
  bien = guardar_texto("lista_reglas", config.reglas) && bien;
  const std::string vacia;
  std::size_t indice = 0;
  for (const char* clave : kEtiquetasDeLista) {
    const std::string& etiqueta = indice < config.etiquetas.size() ? config.etiquetas[indice] : vacia;
    bien = guardar_texto(clave, etiqueta) && bien;
    ++indice;
  }
  Consulta borrar(base_, "DELETE FROM directorios");
  bien = borrar.paso() == SQLITE_DONE && bien;
  std::int64_t orden = 0;
  for (const protocolo::RelayConocido& directorio : config.directorios) {
    protocolo::Escritor escritor;
    protocolo::escribir_relay(escritor, directorio);
    Consulta consulta(base_, "INSERT INTO directorios(orden, directorio) VALUES (?1, ?2)");
    consulta.entero(1, orden).bytes(2, escritor.datos());
    bien = escritor.ok() && consulta.paso() == SQLITE_DONE && bien;
    ++orden;
  }
  if (!bien || !correr(Sentencia::soltar)) {
    correr(Sentencia::volver);
    correr(Sentencia::soltar);
    return false;
  }
  return true;
}
}
