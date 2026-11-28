#include <cstddef>
#include <cstdint>
#include <vector>

#include "directorio_listas_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_lista.h"
#include "common/protocol/marcos.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {

ReglasDeEnlace con_esta_pc() {
  ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = true;
  return reglas;
}

std::vector<Bytes> cuerpos_de(const std::vector<DirectorioParteDeLista>& partes) {
  std::vector<Bytes> cuerpos;
  for (const DirectorioParteDeLista& parte : partes) {
    cuerpos.push_back(cuerpo_de(parte));
  }
  return cuerpos;
}

bool todas_entran(ArmadoDeLista& armado, const std::vector<Bytes>& cuerpos) {
  for (const Bytes& cuerpo : cuerpos) {
    if (!armado.agregar(cuerpo)) {
      return false;
    }
  }
  return true;
}

}

TEST_CASE("PartirListaVaciaDaUnaParte") {
  const auto partes = partir_lista(7, {});
  REQUIRE(partes.size() == 1);
  CHECK(partes[0].version == 7);
  CHECK(partes[0].parte == 0);
  CHECK(partes[0].total == 1);
  CHECK(partes[0].fichas.empty());
  CHECK(partir_lista(0, {}).empty());
  CHECK(partir_lista(0, fichas_numeradas(3, false)).empty());
  ArmadoDeLista armado{ReglasDeEnlace{}};
  CHECK(armado.agregar(cuerpo_de(partes[0])));
  CHECK(armado.completa());
  CHECK(armado.version() == 7);
  CHECK(armado.soltar().empty());
}

TEST_CASE("PartirListaCadaParteEntraEnUnMarco") {
  const auto fichas = fichas_numeradas(100, true);
  const auto partes = partir_lista(9, fichas);
  REQUIRE(partes.size() >= 2);
  CHECK(partes.size() <= kMaximoPartes);
  std::size_t cantidad = 0;
  for (std::size_t i = 0; i < partes.size(); ++i) {
    CHECK(partes[i].version == 9);
    CHECK(partes[i].parte == i);
    CHECK(partes[i].total == partes.size());
    CHECK_FALSE(partes[i].fichas.empty());
    const Bytes cuerpo = cuerpo_de(partes[i]);
    CHECK(cuerpo.size() <= kMaximoBytesParte);
    std::vector<std::uint8_t> marco;
    CHECK(armar_mensaje(partes[i], marco));
    if (i + 1 < partes.size()) {
      CHECK(cuerpo.size() - 14 > 57000);
    }
    for (const FichaPublica& ficha : partes[i].fichas) {
      CHECK(ficha.huella == huella_numero(cantidad));
      ++cantidad;
    }
  }
  CHECK(cantidad == 100);
}

TEST_CASE("PartirListaDeMasDe1MiBQuedaVacia") {
  CHECK(partir_lista(1, fichas_numeradas(294, true)).empty());
  const auto justas = partir_lista(1, fichas_numeradas(293, true));
  CHECK_FALSE(justas.empty());
  CHECK(justas.size() <= kMaximoPartes);
  CHECK(partir_lista(1, fichas_numeradas(2001, false)).empty());
  CHECK_FALSE(partir_lista(1, fichas_numeradas(2000, false)).empty());
  std::vector<FichaPublica> con_mala = fichas_numeradas(3, false);
  con_mala[1].ficha.nombre.clear();
  CHECK(partir_lista(1, con_mala).empty());
  con_mala = fichas_numeradas(3, false);
  con_mala[2].directo.reset();
  CHECK(partir_lista(1, con_mala).empty());
}

TEST_CASE("ArmadoDeListaJuntaEnOrden") {
  const auto fichas = fichas_numeradas(40, true);
  const auto cuerpos = cuerpos_de(partir_lista(1234, fichas));
  REQUIRE(cuerpos.size() == 3);
  ArmadoDeLista armado{ReglasDeEnlace{}};
  CHECK(armado.agregar(cuerpos[0]));
  CHECK_FALSE(armado.completa());
  CHECK(armado.agregar(cuerpos[1]));
  CHECK_FALSE(armado.completa());
  CHECK(armado.agregar(cuerpos[2]));
  CHECK(armado.completa());
  CHECK(armado.version() == 1234);
  const auto lista = armado.soltar();
  REQUIRE(lista.size() == 40);
  for (std::size_t i = 0; i < lista.size(); ++i) {
    CHECK(lista[i].huella == huella_numero(i));
  }
  CHECK_FALSE(armado.completa());
  CHECK(armado.soltar().empty());
}

TEST_CASE("ArmadoDeListaRechazaVersionMezclada") {
  const auto fichas = fichas_numeradas(40, true);
  const auto una = cuerpos_de(partir_lista(10, fichas));
  const auto otra = cuerpos_de(partir_lista(11, fichas));
  ArmadoDeLista armado{ReglasDeEnlace{}};
  CHECK(armado.agregar(una[0]));
  CHECK_FALSE(armado.agregar(otra[1]));
  CHECK_FALSE(armado.completa());
  CHECK_FALSE(armado.agregar(una[1]));
  CHECK_FALSE(armado.agregar(una[2]));
  CHECK(armado.soltar().empty());
  const auto mas_partes = cuerpos_de(partir_lista(10, fichas_numeradas(60, true)));
  REQUIRE(mas_partes.size() > una.size());
  ArmadoDeLista con_otro_total{ReglasDeEnlace{}};
  CHECK(con_otro_total.agregar(una[0]));
  CHECK_FALSE(con_otro_total.agregar(mas_partes[1]));
}

TEST_CASE("ArmadoDeListaRechazaParteSalteada") {
  const auto cuerpos = cuerpos_de(partir_lista(1, fichas_numeradas(40, true)));
  REQUIRE(cuerpos.size() == 3);
  ArmadoDeLista salteada{ReglasDeEnlace{}};
  CHECK(salteada.agregar(cuerpos[0]));
  CHECK_FALSE(salteada.agregar(cuerpos[2]));
  CHECK_FALSE(salteada.agregar(cuerpos[1]));
  ArmadoDeLista repetida{ReglasDeEnlace{}};
  CHECK(repetida.agregar(cuerpos[0]));
  CHECK_FALSE(repetida.agregar(cuerpos[0]));
  ArmadoDeLista sin_la_primera{ReglasDeEnlace{}};
  CHECK_FALSE(sin_la_primera.agregar(cuerpos[1]));
  CHECK(sin_la_primera.version() == 0);
  ArmadoDeLista de_mas{ReglasDeEnlace{}};
  CHECK(todas_entran(de_mas, cuerpos));
  CHECK(de_mas.completa());
  CHECK_FALSE(de_mas.agregar(cuerpos[2]));
  CHECK_FALSE(de_mas.completa());
  const auto con_vacia = partes_a_mano(1, fichas_numeradas(2, false), 1);
  REQUIRE(con_vacia.size() == 2);
  ArmadoDeLista vacia_entre_dos{ReglasDeEnlace{}};
  const Bytes vacia = parte_cruda(1, 0, 2, 0, {});
  CHECK_FALSE(vacia_entre_dos.agregar(vacia));
}

TEST_CASE("ArmadoDeListaRechazaHuellaRepetida") {
  std::vector<FichaPublica> fichas = fichas_numeradas(40, true);
  fichas[39].huella = fichas[0].huella;
  ArmadoDeLista entre_partes{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(entre_partes, partes_a_mano(1, fichas, 17)));
  CHECK_FALSE(entre_partes.completa());
  std::vector<FichaPublica> dos_juntas = fichas_numeradas(3, false);
  dos_juntas[2].huella = dos_juntas[1].huella;
  ArmadoDeLista en_la_misma{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(en_la_misma, partes_a_mano(1, dos_juntas, 10)));
}

TEST_CASE("ArmadoDeListaRechazaMasDe2000") {
  ArmadoDeLista justo{ReglasDeEnlace{}};
  CHECK(todas_entran(justo, partes_a_mano(1, fichas_numeradas(2000, false), 300)));
  CHECK(justo.completa());
  CHECK(justo.soltar().size() == 2000);
  ArmadoDeLista de_mas{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(de_mas, partes_a_mano(1, fichas_numeradas(2001, false), 300)));
  CHECK_FALSE(de_mas.completa());
}

TEST_CASE("ArmadoDeListaRechazaMasDe1MiB") {
  ArmadoDeLista pasada{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(pasada, partes_a_mano(1, fichas_numeradas(294, true), 17)));
  CHECK_FALSE(pasada.completa());
  ArmadoDeLista justa{ReglasDeEnlace{}};
  CHECK(todas_entran(justa, partes_a_mano(1, fichas_numeradas(293, true), 17)));
  CHECK(justa.completa());
  ArmadoDeLista cuerpo_enorme{ReglasDeEnlace{}};
  CHECK_FALSE(cuerpo_enorme.agregar(Bytes(kMaximoBytesParte + 1, 0)));
  ArmadoDeLista cuerpo_chico{ReglasDeEnlace{}};
  CHECK_FALSE(cuerpo_chico.agregar(Bytes(13, 0)));
}

TEST_CASE("ArmadoDeListaRechazaFichaConIpPrivada") {
  std::vector<FichaPublica> fichas = fichas_numeradas(3, false);
  fichas[1].directo = ip("192.168.1.5:7700");
  ArmadoDeLista privada{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(privada, partes_a_mano(1, fichas, 10)));
  fichas[1].directo = ip("127.0.0.1:7700");
  ArmadoDeLista loopback{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(loopback, partes_a_mano(1, fichas, 10)));
  ArmadoDeLista con_permiso{con_esta_pc()};
  CHECK(todas_entran(con_permiso, partes_a_mano(1, fichas, 10)));
  CHECK(con_permiso.completa());
  std::vector<FichaPublica> con_relay = fichas_numeradas(2, false);
  con_relay[0].directo.reset();
  con_relay[0].relay = relay_de_ficha_por_ip("10.0.0.5:7703");
  ArmadoDeLista relay_privado{ReglasDeEnlace{}};
  CHECK_FALSE(todas_entran(relay_privado, partes_a_mano(1, con_relay, 10)));
}

TEST_CASE("ArmadoDeListaRotaNoSeArregla") {
  const auto buena = cuerpos_de(partir_lista(1, fichas_numeradas(40, true)));
  ArmadoDeLista armado{ReglasDeEnlace{}};
  CHECK_FALSE(armado.agregar(Bytes{1, 2, 3}));
  CHECK_FALSE(armado.agregar(buena[0]));
  CHECK_FALSE(armado.agregar(buena[1]));
  CHECK_FALSE(armado.agregar(buena[2]));
  CHECK_FALSE(armado.completa());
  CHECK(armado.soltar().empty());
  ArmadoDeLista a_medias{ReglasDeEnlace{}};
  CHECK(a_medias.agregar(buena[0]));
  CHECK_FALSE(a_medias.agregar(Bytes(buena[1].begin(), buena[1].end() - 1)));
  CHECK_FALSE(a_medias.agregar(buena[1]));
  CHECK_FALSE(a_medias.completa());
  CHECK(a_medias.soltar().empty());
  ArmadoDeLista con_basura{ReglasDeEnlace{}};
  Bytes de_mas = buena[0];
  de_mas.push_back(0);
  CHECK_FALSE(con_basura.agregar(de_mas));
  CHECK_FALSE(con_basura.agregar(buena[0]));
}
