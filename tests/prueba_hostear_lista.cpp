#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <doctest/doctest.h>

#include "caminos_de_prueba.h"
#include "client/ui/hostear.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/textos.h"

namespace ui = ventrik::ui;
namespace protocolo = ventrik::protocolo;
using ventrik::Clave;

namespace {
protocolo::RelayConocido directorio_de_prueba(std::uint8_t marca) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "d" + std::to_string(marca) + ".ventrik.example";
  directorio.camino = caminos_de_prueba::camino_nombre(directorio.nombre, 7702);
  directorio.huella = caminos_de_prueba::huella_de(marca);
  return directorio;
}

protocolo::ConfigDeLista config_llena() {
  protocolo::ConfigDeLista config;
  config.aparecer = true;
  config.oficial = false;
  config.directorios.push_back(directorio_de_prueba(7));
  config.descripcion = "Gente tranquila para jugar de noche";
  config.categoria = protocolo::Categoria::musica;
  config.etiquetas = {"rock", "indie", "noche"};
  config.pais = "AR";
  config.ciudad = "Rosario";
  config.reglas = "Sin insultos y sin spoilers";
  return config;
}

std::string texto_de(const char* arreglo) { return std::string(arreglo); }

template <std::size_t N>
void escribir_en(std::array<char, N>& destino, const std::string& texto) {
  destino.fill('\0');
  std::copy_n(texto.begin(), std::min(texto.size(), N - 1), destino.begin());
}

ui::ListaDelPaso lista_llena() {
  ui::ListaDelPaso lista;
  REQUIRE(protocolo::es_config_de_lista_valida(config_llena()));
  ui::poner_lista(lista, config_llena());
  return lista;
}

protocolo::EstadoEnDirectorio estado_de(protocolo::EstadoDeLista estado, std::uint32_t segundos,
                                        std::optional<protocolo::MotivoDirectorio> motivo = std::nullopt) {
  protocolo::EstadoEnDirectorio resultado;
  resultado.huella = caminos_de_prueba::huella_de(7);
  resultado.estado = estado;
  resultado.motivo = motivo;
  resultado.segundos = segundos;
  return resultado;
}
}

TEST_CASE("PonerListaLlenaLosCampos") {
  ui::ListaDelPaso lista;
  lista.problema = "viejo";
  lista.error = "error del servidor";
  lista.estados.push_back(estado_de(protocolo::EstadoDeLista::listado, 0));
  lista.por_agregar = directorio_de_prueba(3);
  ui::poner(lista.enlace, "ventrik://algo");
  lista.paises = {"Sin pais"};
  lista.codigos = {""};

  ui::poner_lista(lista, config_llena());
  CHECK(lista.config.aparecer);
  CHECK_FALSE(lista.config.oficial);
  CHECK(lista.config.categoria == protocolo::Categoria::musica);
  CHECK(lista.config.pais == "AR");
  CHECK(lista.config.directorios.size() == 1);
  CHECK(texto_de(lista.descripcion.data()) == "Gente tranquila para jugar de noche");
  CHECK(texto_de(lista.etiquetas[0].data()) == "rock");
  CHECK(texto_de(lista.etiquetas[1].data()) == "indie");
  CHECK(texto_de(lista.etiquetas[2].data()) == "noche");
  CHECK(texto_de(lista.ciudad.data()) == "Rosario");
  CHECK(texto_de(lista.reglas.data()) == "Sin insultos y sin spoilers");
  CHECK(lista.problema.empty());
  CHECK(lista.enlace[0] == '\0');
  CHECK_FALSE(lista.por_agregar);
  CHECK(lista.error == "error del servidor");
  CHECK(lista.estados.size() == 1);
  CHECK(lista.paises.size() == 1);
  CHECK(lista.codigos.size() == 1);

  auto menos = config_llena();
  menos.etiquetas = {"jazz"};
  ui::poner_lista(lista, menos);
  CHECK(texto_de(lista.etiquetas[0].data()) == "jazz");
  CHECK(lista.etiquetas[1][0] == '\0');
  CHECK(lista.etiquetas[2][0] == '\0');

  auto largo = config_llena();
  largo.descripcion.assign(500, 'a');
  largo.reglas.assign(1000, 'b');
  ui::poner_lista(lista, largo);
  CHECK(std::strlen(lista.descripcion.data()) == 420);
  CHECK(lista.descripcion.back() == '\0');
  CHECK(std::strlen(lista.reglas.data()) == 900);
  CHECK(lista.reglas.back() == '\0');
}

TEST_CASE("TextoDeEstadoNoComprobado") {
  using protocolo::EstadoDeLista;
  using protocolo::MotivoDirectorio;
  for (const char* codigo : {"es", "en"}) {
    const auto idioma = ventrik::elegir_idioma(codigo);
    const auto directo = [&](std::uint32_t segundos) {
      return ui::texto_de_estado(idioma, estado_de(EstadoDeLista::negado, segundos, MotivoDirectorio::no_responde_directo));
    };
    const std::string plantilla_directa(ventrik::texto(idioma, Clave::hostear_publica_estado_no_comprobado));
    CHECK(directo(270) == ventrik::con_datos(plantilla_directa, {"5"}));
    CHECK(directo(61) == ventrik::con_datos(plantilla_directa, {"2"}));
    CHECK(directo(60) == ventrik::con_datos(plantilla_directa, {"1"}));
    CHECK(directo(0) == ventrik::con_datos(plantilla_directa, {"0"}));

    const std::string plantilla_relay(ventrik::texto(idioma, Clave::hostear_publica_estado_no_comprobado_relay));
    const std::string por_relay = ui::texto_de_estado(
        idioma, estado_de(EstadoDeLista::negado, 270, MotivoDirectorio::no_responde_por_relay));
    CHECK(por_relay == ventrik::con_datos(plantilla_relay, {"5"}));
    CHECK(por_relay != directo(270));

    const std::string plantilla_sin(ventrik::texto(idioma, Clave::hostear_publica_estado_sin_respuesta));
    CHECK(ui::texto_de_estado(idioma, estado_de(EstadoDeLista::sin_respuesta, 300)) ==
          ventrik::con_datos(plantilla_sin, {"5"}));

    for (std::uint8_t numero = 1; numero <= protocolo::kUltimoEstadoDeLista; ++numero) {
      const std::string texto = ui::texto_de_estado(idioma, estado_de(static_cast<EstadoDeLista>(numero), 120));
      CHECK_FALSE(texto.empty());
      CHECK(texto.find('{') == std::string::npos);
    }
    CHECK(ui::texto_de_estado(idioma, estado_de(EstadoDeLista::listado, 0)) ==
          ventrik::con_datos(ventrik::texto(idioma, Clave::hostear_publica_estado_listado), {"0"}));
    CHECK(ui::texto_de_estado(idioma, estado_de(EstadoDeLista::nombre_de_fabrica, 0)) ==
          ventrik::con_datos(ventrik::texto(idioma, Clave::hostear_publica_estado_nombre_de_fabrica), {"0"}));
    CHECK(ui::texto_de_estado(idioma, estado_de(static_cast<EstadoDeLista>(99), 0)) ==
          ui::texto_de_estado(idioma, estado_de(EstadoDeLista::esperando, 0)));
  }
}

TEST_CASE("TextoDeEstadoNegadoConMotivo") {
  using protocolo::EstadoDeLista;
  using protocolo::MotivoDirectorio;
  const std::vector<std::pair<MotivoDirectorio, Clave>> motivos = {
      {MotivoDirectorio::lleno, Clave::hostear_publica_motivo_lleno},
      {MotivoDirectorio::demasiado_rapido, Clave::hostear_publica_motivo_demasiado_rapido},
      {MotivoDirectorio::firma_invalida, Clave::hostear_publica_motivo_firma_invalida},
      {MotivoDirectorio::prueba_de_trabajo, Clave::hostear_publica_motivo_prueba_de_trabajo},
      {MotivoDirectorio::imita_a_otro, Clave::hostear_publica_motivo_imita_a_otro},
      {MotivoDirectorio::nombre_de_fabrica, Clave::hostear_publica_motivo_nombre_de_fabrica},
      {MotivoDirectorio::ficha_invalida, Clave::hostear_publica_motivo_ficha_invalida},
      {MotivoDirectorio::bloqueada, Clave::hostear_publica_motivo_bloqueada},
      {MotivoDirectorio::no_permitido, Clave::hostear_publica_motivo_no_permitido},
      {MotivoDirectorio::no_esta, Clave::hostear_publica_motivo_no_esta},
      {MotivoDirectorio::buzon_lleno, Clave::hostear_publica_motivo_buzon_lleno},
      {MotivoDirectorio::demasiados_desde_tu_red, Clave::hostear_publica_motivo_demasiados_desde_tu_red}};
  for (const char* codigo : {"es", "en"}) {
    const auto idioma = ventrik::elegir_idioma(codigo);
    const std::string plantilla(ventrik::texto(idioma, Clave::hostear_publica_estado_negado));
    for (const auto& [motivo, clave] : motivos) {
      const std::string esperado = ventrik::con_datos(plantilla, {ventrik::texto(idioma, clave), "60"});
      CHECK(ui::texto_de_estado(idioma, estado_de(EstadoDeLista::negado, 3600, motivo)) == esperado);
      CHECK(esperado.find('{') == std::string::npos);
    }
    const std::string sin_motivo = ui::texto_de_estado(idioma, estado_de(EstadoDeLista::negado, 3600));
    CHECK(sin_motivo == ventrik::con_datos(plantilla, {ventrik::texto(idioma, Clave::hostear_publica_motivo_no_permitido), "60"}));
    CHECK(ui::texto_de_estado(idioma, estado_de(EstadoDeLista::negado, 3601, MotivoDirectorio::lleno)) ==
          ventrik::con_datos(plantilla, {ventrik::texto(idioma, Clave::hostear_publica_motivo_lleno), "61"}));
  }
}

TEST_CASE("ListaInvalidaNoSeManda") {
  auto lista = lista_llena();
  const auto bueno = ui::candidato_de_lista(lista);
  REQUIRE(bueno);
  CHECK(bueno->descripcion == "Gente tranquila para jugar de noche");
  CHECK(bueno->reglas == "Sin insultos y sin spoilers");
  CHECK(bueno->ciudad == "Rosario");
  CHECK(bueno->pais == "AR");
  CHECK(bueno->categoria == protocolo::Categoria::musica);
  CHECK(bueno->directorios.size() == 1);
  CHECK_FALSE(bueno->oficial);
  CHECK(bueno->aparecer);

  const auto probar_malo = [&](const std::function<void(ui::ListaDelPaso&)>& estropear) {
    auto mala = lista_llena();
    estropear(mala);
    CHECK_FALSE(ui::candidato_de_lista(mala));
    CHECK(mala.config.descripcion == "Gente tranquila para jugar de noche");
    CHECK(mala.config.etiquetas.size() == 3);
  };
  probar_malo([](ui::ListaDelPaso& l) { escribir_en(l.descripcion, std::string(141, 'a')); });
  probar_malo([](ui::ListaDelPaso& l) { escribir_en(l.descripcion, "con control \x01 adentro"); });
  probar_malo([](ui::ListaDelPaso& l) { escribir_en(l.reglas, std::string(301, 'r')); });
  probar_malo([](ui::ListaDelPaso& l) { escribir_en(l.etiquetas[1], std::string(17, 'e')); });
  probar_malo([](ui::ListaDelPaso& l) { escribir_en(l.ciudad, std::string(40, 'c')); });

  auto con_espacios = lista_llena();
  escribir_en(con_espacios.ciudad, "  Rosario ");
  const auto recortada = ui::candidato_de_lista(con_espacios);
  REQUIRE(recortada);
  CHECK(recortada->ciudad == "Rosario");

  auto con_ocho = lista_llena();
  for (std::uint8_t marca = 20; marca < 27; ++marca) {
    con_ocho.config.directorios.push_back(directorio_de_prueba(marca));
  }
  const auto ocho = ui::candidato_de_lista(con_ocho);
  REQUIRE(ocho);
  CHECK(ocho->directorios.size() == 8);
}


TEST_CASE("EtiquetasVaciasNoSeMandan") {
  auto lista = lista_llena();
  escribir_en(lista.etiquetas[0], "rock");
  escribir_en(lista.etiquetas[1], "");
  escribir_en(lista.etiquetas[2], "noche");
  auto candidato = ui::candidato_de_lista(lista);
  REQUIRE(candidato);
  CHECK(candidato->etiquetas == std::vector<std::string>{"rock", "noche"});

  escribir_en(lista.etiquetas[0], " rock ");
  escribir_en(lista.etiquetas[1], "   ");
  escribir_en(lista.etiquetas[2], "");
  candidato = ui::candidato_de_lista(lista);
  REQUIRE(candidato);
  CHECK(candidato->etiquetas == std::vector<std::string>{"rock"});

  for (auto& etiqueta : lista.etiquetas) {
    escribir_en(etiqueta, "");
  }
  candidato = ui::candidato_de_lista(lista);
  REQUIRE(candidato);
  CHECK(candidato->etiquetas.empty());
}
