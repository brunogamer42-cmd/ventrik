#include <cstdint>
#include <optional>
#include <type_traits>

#include "directorio_mensajes_de_prueba.h"
#include "directory/consultas_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

static_assert(!std::is_default_constructible<ContextoDirectorio>::value, "el contexto lleva referencias");
static_assert(!std::is_copy_constructible<ConsultaDirectorio>::value, "la consulta lleva una conexion");
static_assert(static_cast<int>(Tarea::ninguna) == 0, "ninguna es la primera");
static_assert(std::is_same<decltype(ConsultaDirectorio::tarea), Tarea>::value, "tarea");

TEST_CASE("ConsultasCabValoresDeFabrica") {
  const ConsultaDirectorio consulta(7, red::Direccion{0x7F000001, 50000});
  CHECK(consulta.id == 7);
  CHECK_FALSE(consulta.saludada);
  CHECK(consulta.version == 0);
  CHECK(consulta.tarea == Tarea::ninguna);
  CHECK(consulta.dificultad == 0);
  CHECK(consulta.foto.get() == nullptr);
  CHECK(consulta.siguiente_parte == 0);
  CHECK(consulta.por_enviar_antes == 0);
  CHECK(consulta.conexion.origen().puerto == 50000);
  CHECK(consulta.conexion.por_enviar().empty());
  CHECK_FALSE(consulta.conexion.cortada());
}

TEST_CASE("ConsultasCabNegarDejaElNegadoYDespide") {
  ConsultaDirectorio consulta(1, red::Direccion{0x7F000001, 50000});
  Negativa negativa;
  negativa.motivo = protocolo::MotivoDirectorio::demasiado_rapido;
  negativa.segundos = 60;
  negar(consulta, protocolo::TipoMensaje::directorio_anotar, negativa);
  CHECK(consulta.conexion.despedida());
  CHECK_FALSE(consulta.conexion.cortada());
  protocolo::Ensamblador ensamblador(kMaximoCuerpoDirectorio);
  gsl::span<const std::uint8_t> datos = consulta.conexion.por_enviar();
  REQUIRE_FALSE(datos.empty());
  const auto marco = ensamblador.siguiente(datos);
  REQUIRE(marco.has_value());
  CHECK(marco->tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_negado));
  const auto negado = protocolo::leer_mensaje<protocolo::DirectorioNegado>(marco->cuerpo);
  REQUIRE(negado.has_value());
  CHECK(negado->pedido == protocolo::TipoMensaje::directorio_anotar);
  CHECK(negado->motivo == protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(negado->segundos_de_espera == 60);
}

TEST_CASE("ConsultasCabLeerOCortar") {
  ConsultaDirectorio buena(1, red::Direccion{0x7F000001, 50000});
  protocolo::DirectorioNegado negado;
  negado.pedido = protocolo::TipoMensaje::directorio_baja;
  negado.motivo = protocolo::MotivoDirectorio::no_esta;
  negado.segundos_de_espera = 5;
  protocolo::Marco bueno;
  bueno.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_negado);
  bueno.cuerpo = directorio_de_prueba::cuerpo_de(negado);
  const auto leido = leer_o_cortar<protocolo::DirectorioNegado>(buena, bueno);
  REQUIRE(leido.has_value());
  CHECK(leido->segundos_de_espera == 5);
  CHECK_FALSE(buena.conexion.cortada());

  ConsultaDirectorio mala(2, red::Direccion{0x7F000001, 50001});
  protocolo::Marco basura;
  basura.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_anotar);
  basura.cuerpo = {1, 2, 3};
  CHECK_FALSE(leer_o_cortar<protocolo::DirectorioAnotar>(mala, basura).has_value());
  CHECK(mala.conexion.cortada());
}
