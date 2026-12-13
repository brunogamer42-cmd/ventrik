#include <ostream>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "common/protocol/directorio_reportes.h"
#include "common/red/red.h"
#include "common/textos.h"
#include "directory/base_directorio.h"
#include "directory/buzon.h"
#include "directory/opciones_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

namespace {
constexpr std::uint64_t kHora = 1699999200000ULL;
constexpr std::uint64_t kAhoraMs = 1700000000000ULL;

Idioma castellano() {
  return elegir_idioma("es");
}

Idioma ingles() {
  return elegir_idioma("en");
}

std::string palabra(Idioma idioma, Clave clave) {
  return std::string(texto(idioma, clave));
}

std::string linea_con(Idioma idioma, Clave clave, std::initializer_list<std::string_view> datos) {
  return con_datos(texto(idioma, clave), datos);
}

std::uint32_t guardar(BaseDirectorio& base, std::uint8_t semilla, const std::string& texto_del_reporte = "algo se rompe",
                      const std::string& contacto = "") {
  ReporteDelBuzon reporte;
  reporte.secreto.fill(semilla);
  reporte.tipo = 1;
  reporte.version = "1.2.3";
  reporte.compilacion = 1;
  reporte.recibido = kHora;
  reporte.texto = texto_del_reporte;
  reporte.contacto = contacto;
  reporte.tamano = 100;
  const auto resultado = base.guardar_reporte(reporte);
  REQUIRE(resultado.como == AlGuardar::guardado);
  return resultado.numero;
}

struct Pantalla {
  std::vector<std::string> lineas;
  Mostrar mostrar() {
    return [this](std::string_view linea) { lineas.emplace_back(linea); };
  }
};

void ejecutar(const std::string& orden, BaseDirectorio& base, Pantalla& pantalla) {
  ejecutar_orden(leer_orden(orden, castellano()), base, castellano(), kAhoraMs, pantalla.mostrar());
}
}

TEST_CASE("LeerOrdenEnCastellanoEIngles") {
  using Que = OrdenDeConsola::Que;
  CHECK(leer_orden("lista", castellano()).que == Que::lista);
  CHECK(leer_orden("  LISTA  ", castellano()).que == Que::lista);
  CHECK(leer_orden("ayuda", castellano()).que == Que::ayuda);
  const auto ver = leer_orden("ver 42", castellano());
  CHECK(ver.que == Que::ver);
  CHECK(ver.desde == 42);
  CHECK(ver.hasta == 42);
  const auto resuelto = leer_orden("resuelto 40-45", castellano());
  CHECK(resuelto.que == Que::resuelto);
  CHECK(resuelto.desde == 40);
  CHECK(resuelto.hasta == 45);
  CHECK(leer_orden("resuelto 7", castellano()).hasta == 7);
  for (const Idioma idioma : {castellano(), ingles()}) {
    CHECK(leer_orden(palabra(ingles(), Clave::directorio_orden_lista), idioma).que == Que::lista);
    CHECK(leer_orden(palabra(ingles(), Clave::directorio_orden_ayuda), idioma).que == Que::ayuda);
    CHECK(leer_orden(palabra(ingles(), Clave::directorio_orden_ver) + " 5", idioma).que == Que::ver);
    CHECK(leer_orden(palabra(ingles(), Clave::directorio_orden_resuelto) + " 5-6", idioma).que == Que::resuelto);
    CHECK(leer_orden(palabra(castellano(), Clave::directorio_orden_lista), idioma).que == Que::lista);
  }
  CHECK(leer_orden("", castellano()).que == Que::desconocida);
  CHECK(leer_orden("hola", castellano()).que == Que::desconocida);
  CHECK(leer_orden("lista 3", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ayuda ver", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver", castellano()).que == Que::desconocida);
  CHECK(leer_orden("resuelto", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver 1 2", castellano()).que == Que::desconocida);
}

TEST_CASE("NumeroConYSinR") {
  using Que = OrdenDeConsola::Que;
  CHECK(leer_orden("ver 42", castellano()).desde == 42);
  CHECK(leer_orden("ver R-42", castellano()).desde == 42);
  CHECK(leer_orden("ver r-42", castellano()).desde == 42);
  CHECK(leer_orden("ver R-0042", castellano()).desde == 42);
  CHECK(leer_orden("ver 999999999", castellano()).que == Que::ver);
  CHECK(leer_orden("ver 1000000000", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver 0", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver R-0", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver -5", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver 4x", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver R-", castellano()).que == Que::desconocida);
}

TEST_CASE("RangoAlRevesNoPasa") {
  using Que = OrdenDeConsola::Que;
  CHECK(leer_orden("resuelto 7-3", castellano()).que == Que::desconocida);
  CHECK(leer_orden("resuelto 5-5", castellano()).que == Que::resuelto);
  CHECK(leer_orden("resuelto 5-", castellano()).que == Que::desconocida);
  CHECK(leer_orden("resuelto -5", castellano()).que == Que::desconocida);
  CHECK(leer_orden("resuelto 1-2-3", castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver 1-3", castellano()).que == Que::desconocida);
}

TEST_CASE("RangoDeMasDeDoscientosNoPasa") {
  using Que = OrdenDeConsola::Que;
  const auto cabe = leer_orden("resuelto 1-200", castellano());
  CHECK(cabe.que == Que::resuelto);
  CHECK(cabe.desde == 1);
  CHECK(cabe.hasta == 200);
  CHECK(leer_orden("resuelto 1-201", castellano()).que == Que::desconocida);
  CHECK(leer_orden("resuelto 1-1000", castellano()).que == Que::desconocida);
  CHECK(leer_orden("resuelto 1-999999999", castellano()).que == Que::desconocida);
}

TEST_CASE("LineaLargaNoSeEntiende") {
  using Que = OrdenDeConsola::Que;
  CHECK(leer_orden("ver " + std::string(300, '1'), castellano()).que == Que::desconocida);
  CHECK(leer_orden("lista" + std::string(300, ' '), castellano()).que == Que::desconocida);
  CHECK(leer_orden(std::string(kMaximoLargoDeOrden + 1, 'a'), castellano()).que == Que::desconocida);
  CHECK(leer_orden("ver 1" + std::string(kMaximoLargoDeOrden - 5, ' '), castellano()).que == Que::ver);
}

TEST_CASE("ListaMuestraCincuenta") {
  const auto base = BaseDirectorio::abrir(L"");
  REQUIRE(base != nullptr);
  Pantalla vacia;
  ejecutar("lista", *base, vacia);
  REQUIRE(vacia.lineas.size() == 1);
  CHECK(vacia.lineas[0] == palabra(castellano(), Clave::directorio_consola_ninguno));

  for (std::uint8_t semilla = 1; semilla <= 60; ++semilla) {
    guardar(*base, semilla);
  }
  Pantalla pantalla;
  ejecutar("lista", *base, pantalla);
  REQUIRE(pantalla.lineas.size() == 1 + kMaximoLineasDeLista);
  CHECK(pantalla.lineas[0] == linea_con(castellano(), Clave::directorio_consola_abiertos, {"60", "50"}));
  CHECK(pantalla.lineas[1].find(protocolo::nombre_de_reporte(60)) != std::string::npos);
  CHECK(pantalla.lineas[50].find(protocolo::nombre_de_reporte(11)) != std::string::npos);
}

TEST_CASE("VerMarcaVisto") {
  const auto base = BaseDirectorio::abrir(L"");
  REQUIRE(base != nullptr);
  const auto numero = guardar(*base, 1, "no anda el microfono", "alguien@correo.example");
  Pantalla pantalla;
  ejecutar("ver " + std::to_string(numero), *base, pantalla);
  bool con_texto = false;
  bool con_contacto = false;
  for (const auto& linea : pantalla.lineas) {
    con_texto = con_texto || linea == "  no anda el microfono";
    con_contacto = con_contacto || linea.find("alguien@correo.example") != std::string::npos;
  }
  CHECK(con_texto);
  CHECK(con_contacto);
  CHECK(pantalla.lineas[0].find(protocolo::nombre_de_reporte(numero)) != std::string::npos);
  const auto fila = base->reporte(numero);
  REQUIRE(fila.has_value());
  CHECK(fila->estado == static_cast<std::uint8_t>(protocolo::EstadoDeReporte::visto));

  Pantalla resuelta;
  ejecutar("resuelto " + std::to_string(numero), *base, resuelta);
  Pantalla otra_vez;
  ejecutar("ver " + std::to_string(numero), *base, otra_vez);
  CHECK(base->reporte(numero)->estado == static_cast<std::uint8_t>(protocolo::EstadoDeReporte::resuelto));
}

TEST_CASE("ResueltoBorraContacto") {
  const auto base = BaseDirectorio::abrir(L"");
  REQUIRE(base != nullptr);
  for (std::uint8_t semilla = 1; semilla <= 5; ++semilla) {
    guardar(*base, semilla, "problema " + std::to_string(semilla), "alguien@correo.example");
  }
  Pantalla pantalla;
  ejecutar("resuelto 2-4", *base, pantalla);
  REQUIRE(pantalla.lineas.size() == 1);
  CHECK(pantalla.lineas[0] == linea_con(castellano(), Clave::directorio_consola_marcados, {"3"}));
  for (std::uint32_t numero = 1; numero <= 5; ++numero) {
    const auto fila = base->reporte(numero);
    REQUIRE(fila.has_value());
    const bool marcado = numero >= 2 && numero <= 4;
    CHECK(fila->estado == static_cast<std::uint8_t>(marcado ? protocolo::EstadoDeReporte::resuelto
                                                            : protocolo::EstadoDeReporte::nuevo));
    CHECK(fila->reporte.contacto.empty() == marcado);
  }
  Pantalla repetida;
  ejecutar("resuelto 2-4", *base, repetida);
  REQUIRE(repetida.lineas.size() == 1);
  CHECK(repetida.lineas[0] == linea_con(castellano(), Clave::directorio_consola_marcados, {"0"}));
}

TEST_CASE("NoEstaDiceNoHay") {
  const auto base = BaseDirectorio::abrir(L"");
  REQUIRE(base != nullptr);
  Pantalla pantalla;
  ejecutar("ver 9", *base, pantalla);
  REQUIRE(pantalla.lineas.size() == 1);
  CHECK(pantalla.lineas[0] ==
        linea_con(castellano(), Clave::directorio_consola_no_esta, {protocolo::nombre_de_reporte(9)}));
  Pantalla ayuda;
  ejecutar("ayuda", *base, ayuda);
  REQUIRE(ayuda.lineas.size() == 1);
  CHECK(ayuda.lineas[0] == palabra(castellano(), Clave::directorio_consola_ayuda));
  Pantalla rara;
  ejecutar("quien sos", *base, rara);
  REQUIRE(rara.lineas.size() == 1);
  CHECK(rara.lineas[0] == palabra(castellano(), Clave::directorio_consola_no_entiendo));
}

TEST_CASE("LlegaronSoloUnaVez") {
  const auto base = BaseDirectorio::abrir(L"");
  REQUIRE(base != nullptr);
  OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  red::Despertador despertador;
  ColaDeConsola cola(despertador, castellano());
  for (int vez = 0; vez < 3; ++vez) {
    buzon.contar_recibido();
  }
  REQUIRE(cola.poner("ayuda"));
  Pantalla pantalla;
  atender_consola(cola, buzon, base.get(), pantalla.mostrar());
  REQUIRE(pantalla.lineas.size() == 2);
  CHECK(pantalla.lineas[0] == palabra(castellano(), Clave::directorio_consola_ayuda));
  CHECK(pantalla.lineas[1] == linea_con(castellano(), Clave::directorio_consola_llegaron, {"3"}));

  Pantalla segunda;
  atender_consola(cola, buzon, base.get(), segunda.mostrar());
  CHECK(segunda.lineas.empty());

  buzon.contar_recibido();
  Pantalla sin_base;
  atender_consola(cola, buzon, nullptr, sin_base.mostrar());
  REQUIRE(sin_base.lineas.size() == 1);
  CHECK(sin_base.lineas[0] == linea_con(castellano(), Clave::directorio_consola_llegaron, {"1"}));
}
