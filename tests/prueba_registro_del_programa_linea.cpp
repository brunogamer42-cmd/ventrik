#include <ostream>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/registro_del_programa.h"
#include "common/texto.h"
#include "common/textos.h"

using ventrik::Clave;
using ventrik::cliente::EventoAnotado;
using ventrik::cliente::EventoDelPrograma;
using ventrik::cliente::linea_de_evento;

namespace {
EventoAnotado evento_de(std::uint64_t ms, EventoDelPrograma evento, std::uint32_t a = 0, std::uint32_t b = 0) {
  EventoAnotado anotado;
  anotado.ms = ms;
  anotado.evento = evento;
  anotado.a = a;
  anotado.b = b;
  return anotado;
}

std::string texto_de(ventrik::Idioma idioma, Clave clave) { return std::string(ventrik::texto(idioma, clave)); }

bool empieza_con_hora_fija(const std::string& linea) {
  if (linea.size() < 18) {
    return false;
  }
  for (std::size_t i = 0; i < 16; ++i) {
    const char car = linea[i];
    const bool cifra = car >= '0' && car <= '9';
    if (i == 4 || i == 7) {
      if (car != '-') {
        return false;
      }
    } else if (i == 10) {
      if (car != ' ') {
        return false;
      }
    } else if (i == 13) {
      if (car != ':') {
        return false;
      }
    } else if (!cifra) {
      return false;
    }
  }
  return linea[16] == ' ' && linea[17] == ' ';
}
}

TEST_CASE("LineaDeEventoConDatos") {
  const auto es = ventrik::elegir_idioma("es");
  const std::uint64_t ms = 1700000000000ull;

  const std::string arranco = linea_de_evento(evento_de(ms, EventoDelPrograma::arranco), es);
  CHECK(empieza_con_hora_fija(arranco));
  CHECK(arranco.substr(18) == texto_de(es, Clave::registro_evento_arranco));

  const std::string enviado = linea_de_evento(evento_de(ms, EventoDelPrograma::reporte_enviado, 42, 42), es);
  CHECK(enviado.substr(18) == texto_de(es, Clave::registro_evento_reporte_enviado));
  CHECK(enviado.find("42") == std::string::npos);

  const std::string error = linea_de_evento(evento_de(ms, EventoDelPrograma::cierre_anterior, 3, 0xE06D7363u), es);
  CHECK(error.find("0xE06D7363") != std::string::npos);
  CHECK(error.find(std::string(texto_de(es, Clave::registro_cierre_por_error))) != std::string::npos);
  const std::string sin_despedirse = linea_de_evento(evento_de(ms, EventoDelPrograma::cierre_anterior, 2, 0x1F), es);
  CHECK(sin_despedirse.find("0x0000001F") != std::string::npos);
  CHECK(sin_despedirse.find(std::string(texto_de(es, Clave::registro_cierre_sin_despedirse))) != std::string::npos);
  const std::string bien = linea_de_evento(evento_de(ms, EventoDelPrograma::cierre_anterior, 1, 0), es);
  CHECK(bien.find("0x00000000") != std::string::npos);
  CHECK(bien.find(std::string(texto_de(es, Clave::registro_cierre_bien))) != std::string::npos);

  const std::string guardado = linea_de_evento(evento_de(ms, EventoDelPrograma::reporte_guardado, 7, 0), es);
  CHECK(guardado.substr(18) == ventrik::con_datos(texto_de(es, Clave::registro_evento_reporte_guardado), {"7"}));
  const std::string negado = linea_de_evento(evento_de(ms, EventoDelPrograma::reporte_negado, 4, 120), es);
  CHECK(negado.substr(18) ==
        ventrik::con_datos(texto_de(es, Clave::registro_evento_reporte_negado), {"4", "120"}));

  const auto en = ventrik::elegir_idioma("en");
  CHECK(linea_de_evento(evento_de(ms, EventoDelPrograma::reporte_sin_buzon), en).substr(18) ==
        texto_de(en, Clave::registro_evento_reporte_sin_buzon));
}

TEST_CASE("RegistroConFechaRaraIgualSeArma") {
  const auto es = ventrik::elegir_idioma("es");
  const std::vector<std::uint64_t> horas = {0, 1, 86399999, 1700000000000ull, 4102444800000ull, 253402300799999ull,
                                            253402300800000ull, 0xFFFFFFFFFFFFFFFFull};
  std::vector<EventoAnotado> eventos;
  for (const std::uint64_t ms : horas) {
    for (std::uint8_t tipo = 1; tipo <= 6; ++tipo) {
      eventos.push_back(evento_de(ms, static_cast<EventoDelPrograma>(tipo), 3, 0xFFFFFFFFu));
    }
  }
  std::string registro;
  for (const EventoAnotado& evento : eventos) {
    const std::string linea = linea_de_evento(evento, es);
    CHECK(empieza_con_hora_fija(linea));
    CHECK(ventrik::solo_caracteres_visibles(linea));
    CHECK(ventrik::es_chat_valido(linea));
    registro += linea;
    registro += '\n';
  }
  CHECK(ventrik::es_chat_valido(registro));
  const std::string fuera = linea_de_evento(evento_de(0xFFFFFFFFFFFFFFFFull, EventoDelPrograma::arranco), es);
  CHECK(fuera.substr(0, 16) == "0000-00-00 00:00");
}
