#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

constexpr std::uint64_t kMinuto = 60000ull;
constexpr std::uint64_t kHora = 60 * kMinuto;
constexpr std::uint64_t kDia = 24 * kHora;

cliente::EstadoPublicos lista_con(std::vector<protocolo::FichaPublica> fichas) {
  cliente::EstadoPublicos estado;
  estado.lista_nueva = true;
  estado.fichas = std::move(fichas);
  estado.fecha_ms = kFecha;
  return estado;
}

std::vector<protocolo::FichaPublica> tres_fichas() { return {ficha_numero(1), ficha_numero(2), ficha_numero(3)}; }

bool contiene(const std::string& texto, const std::string& pedazo) { return texto.find(pedazo) != std::string::npos; }

}

TEST_CASE("NovedadDePingNoCopiaFichas") {
  auto pantalla = pantalla_publicos(tres_fichas());
  auto& publicos = pantalla.publicos;
  REQUIRE(publicos.buscables.size() == 3);
  publicos.buscables[0].nombre = L"marca";
  const auto* datos = publicos.estado.fichas.data();
  cliente::EstadoPublicos novedad;
  novedad.numero_de_pings = 1;
  novedad.midiendo = true;
  novedad.fecha_ms = kFecha;
  ui::recibir_publicos(publicos, std::move(novedad), {});
  CHECK(publicos.estado.fichas.data() == datos);
  CHECK(publicos.estado.fichas.size() == 3);
  CHECK(publicos.estado.numero_de_pings == 1);
  CHECK(publicos.estado.midiendo);
  CHECK(publicos.buscables.size() == 3);
  CHECK(publicos.buscables[0].nombre == L"marca");
}

TEST_CASE("NovedadDePingRehaceSoloConOrdenPorPing") {
  auto pantalla = pantalla_publicos(tres_fichas());
  auto& publicos = pantalla.publicos;
  publicos.filtro.orden = cliente::OrdenPublico::ping;
  publicos.rehacer = false;
  cliente::EstadoPublicos con_ping;
  con_ping.numero_de_pings = 1;
  ui::recibir_publicos(publicos, std::move(con_ping), {});
  CHECK(publicos.rehacer);
  publicos.rehacer = false;
  cliente::EstadoPublicos igual;
  igual.numero_de_pings = 1;
  ui::recibir_publicos(publicos, std::move(igual), {});
  CHECK_FALSE(publicos.rehacer);
  publicos.filtro.orden = cliente::OrdenPublico::nombre;
  cliente::EstadoPublicos otro_ping;
  otro_ping.numero_de_pings = 2;
  ui::recibir_publicos(publicos, std::move(otro_ping), {});
  CHECK_FALSE(publicos.rehacer);
  publicos.filtro.orden = cliente::OrdenPublico::personas;
  cliente::EstadoPublicos y_otro;
  y_otro.numero_de_pings = 3;
  ui::recibir_publicos(publicos, std::move(y_otro), {});
  CHECK_FALSE(publicos.rehacer);
  CHECK(publicos.estado.fichas.size() == 3);
}

TEST_CASE("ListaNuevaMantieneElElegidoPorHuella") {
  auto pantalla = pantalla_publicos(tres_fichas());
  auto& publicos = pantalla.publicos;
  publicos.elegida = 2;
  publicos.rehacer = false;
  ui::recibir_publicos(publicos, lista_con({ficha_numero(3), ficha_numero(1)}), {});
  REQUIRE(publicos.elegida.has_value());
  CHECK(*publicos.elegida == 0);
  CHECK(publicos.estado.fichas.size() == 2);
  CHECK(publicos.buscables.size() == 2);
  CHECK(publicos.rehacer);
}

TEST_CASE("ListaNuevaSinElElegidoLoSuelta") {
  auto pantalla = pantalla_publicos(tres_fichas());
  auto& publicos = pantalla.publicos;
  publicos.elegida = 1;
  ui::recibir_publicos(publicos, lista_con({ficha_numero(1), ficha_numero(3)}), {});
  CHECK_FALSE(publicos.elegida.has_value());
  CHECK(publicos.rehacer);
  auto sin_elegida = pantalla_publicos(tres_fichas());
  ui::recibir_publicos(sin_elegida.publicos, lista_con({ficha_numero(1)}), {});
  CHECK_FALSE(sin_elegida.publicos.elegida.has_value());
}

TEST_CASE("ListaNuevaMarcaLosGuardadosYLosQueParecenFalsos") {
  auto pantalla = pantalla_publicos(tres_fichas());
  auto& publicos = pantalla.publicos;
  auto guardado = guardado_numero(2);
  guardado.huella = ficha_numero(2).huella;
  ui::recibir_publicos(publicos, lista_con(tres_fichas()), {guardado});
  REQUIRE(publicos.buscables.size() == 3);
  CHECK_FALSE(publicos.buscables[0].guardado);
  CHECK(publicos.buscables[1].guardado);
  CHECK_FALSE(publicos.buscables[2].guardado);
  ui::recibir_publicos(publicos, lista_con(tres_fichas()), {});
  CHECK_FALSE(publicos.buscables[1].guardado);
}

TEST_CASE("CambiarDeDirectorioVaciaLaLista") {
  auto pantalla = pantalla_publicos(tres_fichas());
  auto& publicos = pantalla.publicos;
  publicos.filas = {cliente::FilaPublica{0, true}, cliente::FilaPublica{2, false}};
  publicos.elegida = 1;
  publicos.rehacer = false;
  publicos.filtro.texto = "escuadron";
  ui::vaciar_publicos(publicos);
  CHECK(publicos.estado.fichas.empty());
  CHECK(publicos.estado.bajando);
  CHECK_FALSE(publicos.estado.midiendo);
  CHECK_FALSE(publicos.estado.lista_nueva);
  CHECK(publicos.estado.fecha_ms == 0);
  CHECK(publicos.buscables.empty());
  CHECK(publicos.filas.empty());
  CHECK_FALSE(publicos.elegida.has_value());
  CHECK(publicos.rehacer);
  CHECK(publicos.directorios.size() == 2);
  CHECK(publicos.filtro.texto == "escuadron");
}

TEST_CASE("HaceCuantoConFechaFuturaDiceRecien") {
  const auto idioma = ventrik::elegir_idioma("es");
  const std::string recien = ui::hace_cuanto(idioma, "Oficial", kFecha - 10000, kFecha);
  CHECK_FALSE(recien.empty());
  CHECK(ui::hace_cuanto(idioma, "Oficial", kFecha, kFecha) == recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", kFecha - kMinuto + 1, kFecha) == recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", kFecha + 1, kFecha) == recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", kFecha + 10 * kDia, kFecha) == recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", UINT64_MAX, kFecha) == recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", 5, 0) == recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", kFecha - kMinuto, kFecha) != recien);
  CHECK(ui::hace_cuanto(idioma, "Oficial", 0, kFecha).empty());
  CHECK(ui::hace_cuanto(idioma, "Oficial", 0, 0).empty());
  CHECK(ui::hace_cuanto(idioma, "Oficial", 0, UINT64_MAX).empty());
}

TEST_CASE("HaceCuantoMinutosHorasYDias") {
  for (const char* codigo : {"es", "en"}) {
    const auto idioma = ventrik::elegir_idioma(codigo);
    const auto dice = [&](std::uint64_t pasado) { return ui::hace_cuanto(idioma, "Oficial", kFecha - pasado, kFecha); };
    CHECK(contiene(dice(5 * kMinuto), "Oficial"));
    CHECK(contiene(dice(5 * kMinuto), "5"));
    CHECK(contiene(dice(59 * kMinuto), "59"));
    CHECK(contiene(dice(3 * kHora), "3"));
    CHECK_FALSE(contiene(dice(60 * kMinuto), "60"));
    CHECK(contiene(dice(60 * kMinuto), "1"));
    CHECK(contiene(dice(47 * kHora), "47"));
    CHECK_FALSE(contiene(dice(48 * kHora), "48"));
    CHECK(contiene(dice(48 * kHora), "2"));
    CHECK(contiene(dice(5 * kDia), "5"));
    CHECK(contiene(dice(999 * kDia), "999"));
    CHECK(contiene(dice(5000 * kDia), "999"));
    CHECK_FALSE(contiene(dice(5000 * kDia), "5000"));
    CHECK(dice(5000 * kDia) == dice(999 * kDia));
    CHECK(dice(5 * kMinuto) != dice(5 * kHora));
    CHECK(dice(5 * kHora) != dice(5 * kDia));
    CHECK(dice(5 * kMinuto) != dice(5 * kDia));
  }
}
