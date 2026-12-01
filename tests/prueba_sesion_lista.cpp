#include <optional>
#include <type_traits>

#include "cliente_de_prueba.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/pedidos.h"
#include "client/sesion.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;

static_assert(std::is_constructible<ventrik::cliente::Novedad, ConfigDeListaDelServidor>::value,
              "la sesion publica la config de lista");
static_assert(std::is_constructible<ventrik::cliente::Orden, PedirConfigDeLista>::value,
              "la sesion manda el pedido de la config de lista");
static_assert(std::is_constructible<ventrik::cliente::Orden, CambiarConfigDeLista>::value,
              "la sesion manda el cambio de la config de lista");

TEST_CASE("SesionPublicaLaConfigDeLista") {
  ventrik::servidor::Opciones opciones;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  ServidorDePrueba servidor(opciones);

  Cliente beto(servidor, "Beto");
  beto.entrar();
  ventrik::cliente::Orden pedir = PedirConfigDeLista{};
  beto.ordenar(pedir);
  CHECK(beto.esperar<Negado>([](const Negado& n) {
    return n.pedido == TipoMensaje::pedir_config_de_lista && n.motivo == MotivoNegado::sin_permiso;
  }));
  CambiarConfigDeLista ajeno;
  ajeno.config.categoria = Categoria::charla;
  beto.ordenar(ajeno);
  CHECK(beto.esperar<Negado>([](const Negado& n) {
    return n.pedido == TipoMensaje::cambiar_config_de_lista && n.motivo == MotivoNegado::sin_permiso;
  }));

  Cliente ana(servidor, "Ana", opciones.codigo_dueno);
  ana.entrar();
  ana.ordenar(PedirConfigDeLista{});
  const auto inicial = ana.esperar<ConfigDeListaDelServidor>();
  REQUIRE(inicial);
  CHECK(inicial->config.descripcion.empty());
  CHECK(inicial->config.directorios.empty());

  CambiarConfigDeLista cambio;
  cambio.config.categoria = Categoria::musica;
  cambio.config.descripcion = "Gente tranquila para jugar de noche";
  cambio.config.etiquetas = {"rock", "indie"};
  cambio.config.pais = "AR";
  cambio.config.ciudad = "Rosario";
  cambio.config.reglas = "Sin insultos";
  ana.ordenar(cambio);
  const auto nueva = ana.esperar<ConfigDeListaDelServidor>([](const ConfigDeListaDelServidor& c) {
    return c.config.descripcion == "Gente tranquila para jugar de noche";
  });
  REQUIRE(nueva);
  CHECK(nueva->config.categoria == Categoria::musica);
  CHECK(nueva->config.etiquetas.size() == 2);
  CHECK(nueva->config.pais == "AR");
  CHECK(nueva->config.ciudad == "Rosario");
  CHECK(nueva->config.reglas == "Sin insultos");
  CHECK(ana.no_llega<Negado>());
}
