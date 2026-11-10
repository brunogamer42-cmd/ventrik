#include "server/base.h"

#include <utility>

#include <sqlite3.h>

#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "server/consulta.h"

namespace ventrik::servidor {
namespace {
constexpr std::pair<const char*, bool protocolo::ConfigDeRed::*> kBooleanasDeRed[] = {
    {"red_upnp", &protocolo::ConfigDeRed::upnp},
    {"red_usar_relay", &protocolo::ConfigDeRed::usar_relay},
    {"red_ocultar_ip", &protocolo::ConfigDeRed::ocultar_ip},
    {"red_aparecer", &protocolo::ConfigDeRed::aparecer_en_red_local},
    {"red_publicas", &protocolo::ConfigDeRed::abrir_en_redes_publicas},
    {"solo_con_invitacion", &protocolo::ConfigDeRed::solo_con_invitacion}};
}

LecturaDeRed Base::leer_config_de_red() {
  if (!es_su_hilo()) {
    return LecturaDeRed{};
  }
  protocolo::ConfigDeRed leida;
  int paso = 0;
  {
    Consulta consulta(base_,
                      "SELECT clave, valor FROM config WHERE clave IN ('red_puerto', 'red_upnp', 'red_usar_relay',"
                      " 'red_ocultar_ip', 'red_aparecer', 'red_publicas', 'solo_con_invitacion')");
    while ((paso = consulta.paso()) == SQLITE_ROW) {
      const std::string clave = consulta.columna_texto(0);
      const std::int64_t valor = consulta.columna_entero(1);
      if (clave == "red_puerto") {
        if (valor < 1024 || valor > 65535) {
          return LecturaDeRed{};
        }
        leida.puerto = static_cast<std::uint16_t>(valor);
      } else {
        if (valor != 0 && valor != 1) {
          return LecturaDeRed{};
        }
        for (const auto& kv : kBooleanasDeRed) {
          if (clave == kv.first) {
            leida.*kv.second = valor == 1;
          }
        }
      }
    }
    if (paso != SQLITE_DONE) {
      return LecturaDeRed{};
    }
  }
  {
    Consulta consulta(base_, "SELECT valor FROM textos WHERE clave = 'red_placa'");
    paso = consulta.paso();
    if (paso == SQLITE_ROW) {
      leida.placa = consulta.columna_texto(0);
    } else if (paso != SQLITE_DONE) {
      return LecturaDeRed{};
    }
  }
  {
    Consulta consulta(base_, "SELECT relay FROM relays ORDER BY orden LIMIT ?1");
    consulta.entero(1, static_cast<std::int64_t>(protocolo::kMaximoRelays) + 1);
    while ((paso = consulta.paso()) == SQLITE_ROW) {
      protocolo::Lector lector(consulta.columna_blob(0));
      protocolo::RelayConocido relay;
      protocolo::leer_relay(lector, relay);
      if (!lector.ok() || !lector.terminado()) {
        return LecturaDeRed{};
      }
      leida.relays.push_back(std::move(relay));
    }
    if (paso != SQLITE_DONE) {
      return LecturaDeRed{};
    }
  }
  if (!protocolo::es_config_de_red_valida(leida)) {
    return LecturaDeRed{};
  }
  return leida;
}

bool Base::guardar_config_de_red(const protocolo::ConfigDeRed& config) {
  if (!es_su_hilo() || !protocolo::es_config_de_red_valida(config) || !correr(Sentencia::marcar)) {
    return false;
  }
  bool bien = true;
  for (const auto& kv : kBooleanasDeRed) {
    Consulta consulta(base_, "INSERT OR REPLACE INTO config(clave, valor) VALUES (?1, ?2)");
    consulta.texto(1, kv.first).entero(2, config.*kv.second ? 1 : 0);
    bien = consulta.paso() == SQLITE_DONE && bien;
  }
  {
    Consulta consulta(base_, "INSERT OR REPLACE INTO config(clave, valor) VALUES ('red_puerto', ?1)");
    consulta.entero(1, config.puerto);
    bien = consulta.paso() == SQLITE_DONE && bien;
  }
  bien = guardar_texto("red_placa", config.placa) && bien;
  Consulta borrar(base_, "DELETE FROM relays");
  bien = borrar.paso() == SQLITE_DONE && bien;
  std::int64_t orden = 0;
  for (const protocolo::RelayConocido& relay : config.relays) {
    protocolo::Escritor escritor;
    protocolo::escribir_relay(escritor, relay);
    Consulta consulta(base_, "INSERT INTO relays(orden, relay) VALUES (?1, ?2)");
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
