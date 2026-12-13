#include <ostream>
#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "client/guardados.h"
#include "client/registro_del_programa.h"
#include "client/reportes.h"
#include "common/protocol/directorio.h"
#include "common/texto.h"
#include "common/utf.h"

using ventrik::cliente::EventoAnotado;
using ventrik::cliente::EventoDelPrograma;
using ventrik::cliente::Guardados;
using ventrik::cliente::PersonaGuardada;
using ventrik::cliente::ServidorGuardado;
using ventrik::cliente::limpiar_linea;
using ventrik::cliente::linea_de_evento;
using ventrik::cliente::palabras_privadas;
using ventrik::cliente::registro_para_reporte;

namespace {
using Privadas = std::vector<std::string>;
using Eventos = std::vector<EventoAnotado>;

EventoAnotado evento_de(std::uint64_t ms, EventoDelPrograma evento, std::uint32_t a = 0, std::uint32_t b = 0) {
  EventoAnotado anotado;
  anotado.ms = ms;
  anotado.evento = evento;
  anotado.a = a;
  anotado.b = b;
  return anotado;
}

std::vector<std::string> lineas_de(const std::string& registro) {
  std::vector<std::string> lineas;
  std::size_t desde = 0;
  while (!registro.empty()) {
    const std::size_t fin = registro.find('\n', desde);
    lineas.push_back(registro.substr(desde, fin == std::string::npos ? std::string::npos : fin - desde));
    if (fin == std::string::npos) {
      break;
    }
    desde = fin + 1;
  }
  return lineas;
}

std::size_t cuantas(const Privadas& privadas, const std::string& palabra) {
  return static_cast<std::size_t>(std::count(privadas.begin(), privadas.end(), palabra));
}

Eventos guardados_numerados(std::uint32_t desde, std::uint32_t hasta) {
  Eventos eventos;
  for (std::uint32_t i = desde; i < hasta; ++i) {
    eventos.push_back(evento_de(1700000000000ull + i * 60000ull, EventoDelPrograma::reporte_guardado, i));
  }
  return eventos;
}
}  // namespace

TEST_CASE("PrivadasSinRepetidasNiVacias") {
  Guardados guardados;
  guardados.nombre = "Juancho";
  ServidorGuardado servidor;
  servidor.nombre = "Los Pibes";
  servidor.nombre_canal = "";
  servidor.nombre_servidor = "JUANCHO";
  PersonaGuardada corta;
  corta.nombre = "Ab";
  PersonaGuardada larga;
  larga.nombre = "Marta";
  servidor.personas = {corta, larga};
  guardados.servidores.push_back(servidor);

  const Privadas privadas = palabras_privadas(guardados);
  CHECK(cuantas(privadas, "juancho") == 1);
  CHECK(cuantas(privadas, "los pibes") == 1);
  CHECK(cuantas(privadas, "marta") == 1);
  CHECK(cuantas(privadas, "ab") == 0);
  CHECK(cuantas(privadas, "") == 0);
  for (const std::string& palabra : privadas) {
    CHECK(ventrik::cantidad_de_letras(palabra) >= ventrik::cliente::kMinimoPalabraPrivada);
  }
  for (std::size_t i = 1; i < privadas.size(); ++i) {
    CHECK(privadas[i - 1].size() >= privadas[i].size());
  }
  CHECK(privadas.size() <= ventrik::cliente::kMaximoPalabrasPrivadas);
  CHECK(palabras_privadas(Guardados()).size() <= 2);
}

TEST_CASE("PrivadasEnMinusculas") {
  Guardados guardados;
  guardados.nombre = std::string("SALA \xC3\x91") + "AND" + "\xC3\x9A";
  const Privadas privadas = palabras_privadas(guardados);
  CHECK(cuantas(privadas, std::string("sala \xC3\xB1") + "and" + "\xC3\xBA") == 1);
  CHECK(cuantas(privadas, guardados.nombre) == 0);
}

TEST_CASE("RutaDelUsuarioSeTapa") {
  wchar_t nombre[257] = {};
  DWORD largo = 257;
  if (GetUserNameW(nombre, &largo) == 0 || largo < 4) {
    return;
  }
  std::wstring usuario(nombre, largo - 1);
  CharLowerBuffW(&usuario[0], static_cast<DWORD>(usuario.size()));
  const Privadas privadas = palabras_privadas(Guardados());
  CHECK(cuantas(privadas, ventrik::a_utf8(usuario)) == 1);
  const std::string limpia = limpiar_linea("pc " + ventrik::a_utf8(usuario) + " fin", privadas);
  std::wstring baja = ventrik::a_utf16(limpia);
  CharLowerBuffW(&baja[0], static_cast<DWORD>(baja.size()));
  CHECK(baja.find(usuario) == std::wstring::npos);
  CHECK(limpia.find("***") != std::string::npos);
}

TEST_CASE("RegistroConTopeDeDoscientasLineas") {
  const auto es = ventrik::elegir_idioma("es");
  const Eventos anteriores = guardados_numerados(0, 100);
  const Eventos actuales = guardados_numerados(100, 250);
  const std::vector<std::string> lineas = lineas_de(registro_para_reporte(anteriores, actuales, es, Privadas()));
  REQUIRE(lineas.size() == ventrik::protocolo::kMaximoLineasRegistro);
  CHECK(lineas.front() == limpiar_linea(linea_de_evento(anteriores[50], es), Privadas()));
  CHECK(lineas.back() == limpiar_linea(linea_de_evento(actuales.back(), es), Privadas()));
  CHECK(registro_para_reporte(Eventos(), Eventos(), es, Privadas()).empty());
  const std::string pocas = registro_para_reporte(guardados_numerados(0, 2), Eventos(), es, Privadas());
  CHECK(lineas_de(pocas).size() == 2);
  CHECK(pocas.back() != '\n');
}

TEST_CASE("RegistroConTopeDeBytes") {
  const auto es = ventrik::elegir_idioma("es");
  const Eventos eventos = guardados_numerados(0, 300);
  const std::string registro = registro_para_reporte(Eventos(), eventos, es, Privadas());
  CHECK(registro.size() <= ventrik::protocolo::kMaximoBytesRegistro);
  const std::vector<std::string> lineas = lineas_de(registro);
  CHECK(lineas.size() <= ventrik::protocolo::kMaximoLineasRegistro);
  REQUIRE_FALSE(lineas.empty());
  CHECK(lineas.back() == limpiar_linea(linea_de_evento(eventos.back(), es), Privadas()));
}

TEST_CASE("RegistroNoNombraOtrosReportes") {
  const auto es = ventrik::elegir_idioma("es");
  const Eventos eventos = {evento_de(0, EventoDelPrograma::arranco),
                           evento_de(0, EventoDelPrograma::reporte_enviado, 7777, 7777),
                           evento_de(0, EventoDelPrograma::reporte_enviado, 7777, 7777)};
  const std::string registro = registro_para_reporte(Eventos(), eventos, es, Privadas());
  CHECK(lineas_de(registro).size() == 3);
  CHECK(registro.find("7777") == std::string::npos);
}

TEST_CASE("PrivadasUsuarioPrimeroAunqueSobren") {
  wchar_t nombre[257] = {};
  DWORD largo = 257;
  REQUIRE(GetUserNameW(nombre, &largo) != 0);
  std::wstring usuario(nombre, largo - 1);
  CharLowerBuffW(&usuario[0], static_cast<DWORD>(usuario.size()));
  const std::string esperado = ventrik::a_utf8(usuario);
  Guardados guardados;
  ServidorGuardado servidor;
  for (std::size_t i = 0; i < 300; ++i) {
    PersonaGuardada persona;
    persona.nombre = "persona con un nombre bastante largo " + std::to_string(i);
    servidor.personas.push_back(persona);
  }
  guardados.servidores.push_back(servidor);
  const Privadas privadas = palabras_privadas(guardados);
  CHECK(privadas.size() == ventrik::cliente::kMaximoPalabrasPrivadas);
  if (ventrik::cantidad_de_letras(esperado) >= ventrik::cliente::kMinimoPalabraPrivada) {
    CHECK(cuantas(privadas, esperado) == 1);
  }
}
