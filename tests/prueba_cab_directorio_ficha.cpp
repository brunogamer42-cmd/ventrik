#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "common/protocol/directorio_ficha.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("DirectorioCabFichaValoresDeFabrica") {
  const Ficha ficha;
  CHECK(ficha.nombre.empty());
  CHECK(ficha.descripcion.empty());
  CHECK(ficha.categoria == Categoria::charla);
  CHECK(ficha.etiquetas.empty());
  CHECK(ficha.pais.empty());
  CHECK(ficha.ciudad.empty());
  CHECK(ficha.personas == 0);
  CHECK(ficha.tope == 0);
  CHECK_FALSE(ficha.con_contrasena);
  CHECK_FALSE(ficha.solo_con_invitacion);
  CHECK(ficha.nivel == ventrik::Nivel::basico);
  CHECK(ficha.canales.empty());
  CHECK(ficha.reglas.empty());
  const CanalDeFicha canal;
  CHECK(canal.nombre.empty());
  CHECK(canal.personas == 0);
}
