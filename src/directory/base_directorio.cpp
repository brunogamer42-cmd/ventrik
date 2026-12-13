#include "directory/base_directorio.h"

#include <utility>
#include <sqlite3.h>
#include "common/utf.h"
#include "server/consulta.h"

namespace ventrik::directorio {
namespace {
constexpr char kEsquema[] =
    "CREATE TABLE IF NOT EXISTS reportes(numero INTEGER PRIMARY KEY AUTOINCREMENT, secreto BLOB NOT NULL UNIQUE,\n"
    "  tipo INTEGER NOT NULL, version TEXT NOT NULL, compilacion INTEGER NOT NULL, cierre INTEGER NOT NULL,\n"
    "  estado INTEGER NOT NULL DEFAULT 1, recibido INTEGER NOT NULL, cambiado INTEGER NOT NULL, texto TEXT NOT NULL,\n"
    "  tecnicos BLOB, contacto TEXT, tamano INTEGER NOT NULL);\n"
    "CREATE INDEX IF NOT EXISTS reportes_por_estado ON reportes(estado, recibido);\n"
    "CREATE TABLE IF NOT EXISTS nombres(forma TEXT PRIMARY KEY, nombre TEXT NOT NULL, huella BLOB NOT NULL,\n"
    "  visto INTEGER NOT NULL);\n"
    "CREATE INDEX IF NOT EXISTS nombres_por_visto ON nombres(visto);\n"
    "CREATE INDEX IF NOT EXISTS nombres_por_huella ON nombres(huella);";
}

std::unique_ptr<BaseDirectorio> BaseDirectorio::abrir(const std::wstring& archivo) {
  constexpr int kMaximoFila = 64 * 1024;
  std::string ruta;
  if (archivo.empty()) {
    ruta = ":memory:";
  } else {
    ruta = a_utf8(archivo);
  }
  sqlite3* abierta = nullptr;
  if (ruta.empty() ||
      sqlite3_open_v2(ruta.c_str(), &abierta, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
    sqlite3_close(abierta);
    return nullptr;
  }
  auto base = std::make_unique<BaseDirectorio>(Llave{}, abierta);
  if (sqlite3_limit(abierta, SQLITE_LIMIT_LENGTH, kMaximoFila) < 0) {
    return nullptr;
  }
  std::int64_t guardada = -1;
  {
    servidor::Consulta consulta(abierta, "PRAGMA user_version");
    if (consulta.paso() == SQLITE_ROW) {
      guardada = consulta.columna_entero(0);
    }
  }
  if (sqlite3_db_config(abierta, SQLITE_DBCONFIG_DEFENSIVE, 1, static_cast<int*>(nullptr)) != SQLITE_OK ||
      sqlite3_db_config(abierta, SQLITE_DBCONFIG_ENABLE_TRIGGER, 0, static_cast<int*>(nullptr)) != SQLITE_OK ||
      sqlite3_db_config(abierta, SQLITE_DBCONFIG_ENABLE_VIEW, 0, static_cast<int*>(nullptr)) != SQLITE_OK ||
      guardada < 0 || guardada > kVersionBaseDirectorio || !servidor::ejecutar(abierta, kEsquema) ||
      !servidor::ejecutar(abierta, "PRAGMA user_version=1") ||
      !servidor::ejecutar(abierta, "PRAGMA secure_delete=ON")) {
    return nullptr;
  }
  return base;
}

BaseDirectorio::BaseDirectorio(Llave, sqlite3* base) : base_(base) {}

BaseDirectorio::~BaseDirectorio() { sqlite3_close(base_); }

int BaseDirectorio::version() {
  std::int64_t guardada = 0;
  servidor::Consulta consulta(base_, "PRAGMA user_version");
  if (consulta.paso() == SQLITE_ROW) {
    guardada = consulta.columna_entero(0);
  }
  return static_cast<int>(guardada);
}
}
