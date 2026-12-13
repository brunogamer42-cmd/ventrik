#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "client/horas.h"
#include "common/protocol/directorio_reportes.h"
#include "common/textos.h"
#include "common/utf.h"
#include "directory/base_directorio.h"
#include "directory/buzon.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

namespace {
constexpr std::uint64_t kHora = 1699999200000ULL;

Idioma castellano() {
  return elegir_idioma("es");
}

std::string palabra(Clave clave) {
  return std::string(texto(castellano(), clave));
}

FilaDeReporte fila_con(const std::string& texto_del_reporte) {
  FilaDeReporte fila;
  fila.numero = 7;
  fila.estado = 0;
  fila.reporte.tipo = 1;
  fila.reporte.version = "1.2.3";
  fila.reporte.compilacion = 1;
  fila.reporte.recibido = kHora;
  fila.reporte.texto = texto_del_reporte;
  fila.reporte.tamano = 100;
  return fila;
}

std::vector<std::string> mostrar(const FilaDeReporte& fila) {
  std::vector<std::string> lineas;
  mostrar_reporte(fila, castellano(), [&lineas](std::string_view linea) { lineas.emplace_back(linea); });
  return lineas;
}

bool alguna_contiene(const std::vector<std::string>& lineas, const std::string& buscado) {
  for (const auto& linea : lineas) {
    if (linea.find(buscado) != std::string::npos) {
      return true;
    }
  }
  return false;
}

bool contiene(const std::string& linea, const std::string& buscado) {
  return linea.find(buscado) != std::string::npos;
}
}

TEST_CASE("TextoConControlesLosSaca") {
  const auto fila = fila_con("\x1b[31mrojo");
  const auto linea = linea_de_lista(fila, castellano());
  CHECK(linea.find('\x1b') == std::string::npos);
  CHECK(contiene(linea, "[31mrojo"));
  CHECK_FALSE(contiene(linea, palabra(Clave::directorio_consola_danado)));
  for (const auto& mostrada : mostrar(fila)) {
    CHECK(mostrada.find('\x1b') == std::string::npos);
  }
}

TEST_CASE("TextoNoUtf8SeMuestraDanado") {
  const auto fila = fila_con("abc\xFF\xFE");
  CHECK(contiene(linea_de_lista(fila, castellano()), palabra(Clave::directorio_consola_danado)));
  const auto lineas = mostrar(fila);
  CHECK(alguna_contiene(lineas, palabra(Clave::directorio_consola_danado)));
  for (const auto& mostrada : lineas) {
    CHECK(es_utf8_valido(mostrada));
  }
}

TEST_CASE("FilaDanadaSeMuestraDanada") {
  auto fila = fila_con("no se mira");
  fila.danada = true;
  CHECK(linea_de_lista(fila, castellano()) ==
        protocolo::nombre_de_reporte(7) + "  " + palabra(Clave::directorio_consola_danado));
  CHECK_FALSE(contiene(linea_de_lista(fila, castellano()), "no se mira"));
}

TEST_CASE("SinContactoLoDice") {
  auto fila = fila_con("algo se rompe");
  CHECK(alguna_contiene(mostrar(fila), palabra(Clave::directorio_reporte_sin_contacto)));
  fila.reporte.contacto = "ana@correo.com";
  const auto lineas = mostrar(fila);
  CHECK(alguna_contiene(lineas, "ana@correo.com"));
  CHECK_FALSE(alguna_contiene(lineas, palabra(Clave::directorio_reporte_sin_contacto)));
}

TEST_CASE("LineaCortaSinPartirLetras") {
  std::string largo = "a";
  for (int i = 0; i < 100; ++i) {
    largo += "\xC3\xB1";
  }
  const auto linea = linea_de_lista(fila_con(largo), castellano());
  const auto corte = linea.rfind("  ");
  REQUIRE(corte != std::string::npos);
  const auto visto = linea.substr(corte + 2);
  CHECK(visto.size() == 59);
  CHECK(visto.front() == 'a');
  CHECK(es_utf8_valido(visto));
  CHECK_FALSE(contiene(linea, palabra(Clave::directorio_consola_danado)));
}

TEST_CASE("SoloLaPrimeraLineaVaEnLaLista") {
  const auto linea = linea_de_lista(fila_con("primera\nsegunda"), castellano());
  CHECK(contiene(linea, "primera"));
  CHECK_FALSE(contiene(linea, "segunda"));
  CHECK(alguna_contiene(mostrar(fila_con("primera\nsegunda")), "segunda"));
}

TEST_CASE("ListaConInvisiblesNoLosMuestra") {
  const std::string texto_del_reporte =
      std::string("hola") + "\xE2\x80\x8B" + " " + "\xE2\x80\xAE" + "mundo";
  const auto linea = linea_de_lista(fila_con(texto_del_reporte), castellano());
  CHECK(contiene(linea, "hola mundo"));
  CHECK_FALSE(contiene(linea, "\xE2\x80\x8B"));
  CHECK_FALSE(contiene(linea, "\xE2\x80\xAE"));
  CHECK_FALSE(contiene(linea, palabra(Clave::directorio_consola_danado)));
  for (const auto& mostrada : mostrar(fila_con(texto_del_reporte))) {
    CHECK_FALSE(contiene(mostrada, "\xE2\x80\x8B"));
    CHECK_FALSE(contiene(mostrada, "\xE2\x80\xAE"));
  }
}

TEST_CASE("EmojiNoDaDanado") {
  const std::string pulgar = "\xF0\x9F\x91\x8D";
  const std::string texto_del_reporte = std::string("va ") + pulgar + "\xEF\xB8\x8F";
  const auto linea = linea_de_lista(fila_con(texto_del_reporte), castellano());
  CHECK(contiene(linea, pulgar));
  CHECK_FALSE(contiene(linea, "\xEF\xB8\x8F"));
  CHECK_FALSE(contiene(linea, palabra(Clave::directorio_consola_danado)));
  CHECK(es_utf8_valido(linea));
}

TEST_CASE("CompilacionCeroDiceSinDatos") {
  auto fila = fila_con("algo");
  fila.reporte.compilacion = 0;
  const auto sin_datos = linea_de_lista(fila, castellano());
  CHECK(contiene(sin_datos, palabra(Clave::reportar_previa_sin_datos)));
  CHECK_FALSE(contiene(sin_datos, palabra(Clave::reportar_previa_moderna)));
  CHECK_FALSE(contiene(sin_datos, palabra(Clave::reportar_previa_clasica)));
  fila.reporte.compilacion = 1;
  CHECK_FALSE(contiene(linea_de_lista(fila, castellano()), palabra(Clave::reportar_previa_sin_datos)));
}

TEST_CASE("LaLineaLlevaLosDatosEnOrden") {
  auto fila = fila_con("se cuelga");
  fila.estado = static_cast<std::uint8_t>(protocolo::EstadoDeReporte::visto);
  fila.reporte.cierre = true;
  const auto linea = linea_de_lista(fila, castellano());
  CHECK(linea.rfind(protocolo::nombre_de_reporte(7), 0) == 0);
  CHECK(contiene(linea, palabra(Clave::reportar_estado_visto)));
  CHECK((contiene(linea, palabra(Clave::reportar_algo_anda_mal)) ||
         contiene(linea, palabra(Clave::reportar_tengo_una_idea))));
  CHECK(contiene(linea, "1.2.3"));
  CHECK(contiene(linea, cliente::fecha_y_hora_local(kHora)));
  CHECK(contiene(linea, "se cuelga"));
  const auto cierre = "(" + palabra(Clave::directorio_reporte_cierre) + ")";
  REQUIRE(linea.size() >= cierre.size());
  CHECK(linea.compare(linea.size() - cierre.size(), cierre.size(), cierre) == 0);
}
