#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "directorio_mensajes_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_reportes.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {

DirectorioMandarReporte reporte_comun() {
  DirectorioMandarReporte reporte;
  for (std::size_t i = 0; i < reporte.secreto.size(); ++i) {
    reporte.secreto[i] = static_cast<std::uint8_t>(i + 1);
  }
  reporte.prueba_de_trabajo = 0x0102030405060708ULL;
  reporte.tipo = TipoDeReporte::tengo_una_idea;
  reporte.despues_de_un_cierre = true;
  reporte.texto = "Se corta el audio\ncada tanto";
  DatosTecnicos datos;
  datos.version = ventrik::VersionPrograma{0, 8, 1};
  datos.compilacion = Compilacion::clasica;
  datos.windows = "Windows XP SP3";
  datos.procesador = "Atom N270";
  datos.memoria_mb = 1024;
  datos.registro = "linea uno\nlinea dos\nlinea tres";
  reporte.datos = datos;
  reporte.contacto = "alguien@example.org";
  return reporte;
}

Bytes cuerpo_a_mano(const DirectorioMandarReporte& reporte, std::uint8_t banderas) {
  Escritor escritor;
  escritor.escribir_bytes(reporte.secreto);
  escritor.escribir_u64(reporte.prueba_de_trabajo);
  escritor.escribir_u8(static_cast<std::uint8_t>(reporte.tipo));
  escritor.escribir_u8(banderas);
  escritor.escribir_texto(reporte.texto, 65535);
  if ((banderas & 2) != 0 && reporte.datos) {
    const DatosTecnicos& datos = *reporte.datos;
    escritor.escribir_u16(datos.version.mayor);
    escritor.escribir_u16(datos.version.menor);
    escritor.escribir_u16(datos.version.parche);
    escritor.escribir_u8(static_cast<std::uint8_t>(datos.compilacion));
    escritor.escribir_texto(datos.windows, 65535);
    escritor.escribir_texto(datos.procesador, 65535);
    escritor.escribir_u32(datos.memoria_mb);
    escritor.escribir_texto(datos.registro, 65535);
  }
  escritor.escribir_texto(reporte.contacto, 65535);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

std::string registro_de_lineas(std::size_t lineas) {
  std::string registro;
  for (std::size_t i = 0; i < lineas; ++i) {
    registro += (i == 0 ? "l" : "\nl");
  }
  return registro;
}

std::array<std::uint8_t, kBytesSecretoDeReporte> secreto_numero(std::uint8_t numero) {
  std::array<std::uint8_t, kBytesSecretoDeReporte> secreto{};
  secreto.fill(numero);
  return secreto;
}

}

TEST_CASE("ReporteIdaYVuelta") {
  const DirectorioMandarReporte reporte = reporte_comun();
  const Bytes bytes = cuerpo_de(reporte);
  const auto leido = leido_como<DirectorioMandarReporte>(bytes);
  REQUIRE(leido);
  CHECK(leido->secreto == reporte.secreto);
  CHECK(leido->prueba_de_trabajo == 0x0102030405060708ULL);
  CHECK(leido->tipo == TipoDeReporte::tengo_una_idea);
  CHECK(leido->despues_de_un_cierre);
  CHECK(leido->texto == reporte.texto);
  REQUIRE(leido->datos.has_value());
  CHECK(leido->datos->version == ventrik::VersionPrograma{0, 8, 1});
  CHECK(leido->datos->compilacion == Compilacion::clasica);
  CHECK(leido->datos->windows == "Windows XP SP3");
  CHECK(leido->datos->procesador == "Atom N270");
  CHECK(leido->datos->memoria_mb == 1024);
  CHECK(leido->datos->registro == "linea uno\nlinea dos\nlinea tres");
  CHECK(leido->contacto == "alguien@example.org");
  CHECK(cuerpo_de(*leido) == bytes);
  CHECK(bytes[41] == 3);
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(de_mas));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(Bytes(bytes.begin(), bytes.end() - 1)));
  CHECK(cuerpo_a_mano(reporte, 3) == bytes);
}

TEST_CASE("ReporteSinDatosTecnicos") {
  DirectorioMandarReporte reporte;
  reporte.texto = "a";
  reporte.tipo = TipoDeReporte::algo_anda_mal;
  const Bytes bytes = cuerpo_de(reporte);
  CHECK(bytes.size() == 47);
  CHECK(bytes[40] == 1);
  CHECK(bytes[41] == 0);
  const auto leido = leido_como<DirectorioMandarReporte>(bytes);
  REQUIRE(leido);
  CHECK_FALSE(leido->datos.has_value());
  CHECK_FALSE(leido->despues_de_un_cierre);
  CHECK(leido->contacto.empty());
  reporte.despues_de_un_cierre = true;
  const Bytes con_cierre = cuerpo_de(reporte);
  CHECK(con_cierre[41] == 1);
  CHECK(con_cierre.size() == 47);
  Bytes dice_datos = bytes;
  dice_datos[41] = 2;
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(dice_datos));
}

TEST_CASE("ReportePruebaVaDespuesDelSecreto") {
  const Bytes bytes = cuerpo_de(reporte_comun());
  REQUIRE(bytes.size() > 42);
  for (std::size_t i = 0; i < 32; ++i) {
    CHECK(bytes[i] == i + 1);
  }
  CHECK(Bytes(bytes.begin() + 32, bytes.begin() + 40) == Bytes{8, 7, 6, 5, 4, 3, 2, 1});
  CHECK(bytes[40] == 2);
}

TEST_CASE("ReporteConRegistroDe201LineasNoPasa") {
  DirectorioMandarReporte reporte = reporte_comun();
  reporte.datos->registro = registro_de_lineas(200);
  CHECK_FALSE(no_se_escribe_mensaje(reporte));
  CHECK(leido_como<DirectorioMandarReporte>(cuerpo_de(reporte)));
  reporte.datos->registro = registro_de_lineas(201);
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte.datos->registro = "uno\n\ttab";
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte.datos->registro = "uno\r\ndos";
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
}

TEST_CASE("ReporteConRegistroDeMasDe32KBNoPasa") {
  DirectorioMandarReporte reporte = reporte_comun();
  reporte.datos->registro = std::string(32768, 'a');
  CHECK_FALSE(no_se_escribe_mensaje(reporte));
  CHECK(leido_como<DirectorioMandarReporte>(cuerpo_de(reporte)));
  reporte.datos->registro = std::string(32769, 'a');
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte = reporte_comun();
  reporte.datos->windows = std::string(65, 'w');
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte = reporte_comun();
  reporte.datos->procesador = std::string(65, 'p');
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte = reporte_comun();
  reporte.datos->windows = "Windows\nXP";
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte = reporte_comun();
  reporte.datos->memoria_mb = kMaximoMemoriaMb;
  CHECK_FALSE(no_se_escribe_mensaje(reporte));
  reporte.datos->memoria_mb = kMaximoMemoriaMb + 1;
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
}

TEST_CASE("ReporteContactoConSaltoNoPasa") {
  DirectorioMandarReporte reporte = reporte_comun();
  reporte.contacto = "a\nb";
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte.contacto = std::string(129, 'c');
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte.contacto = std::string(128, 'c');
  CHECK_FALSE(no_se_escribe_mensaje(reporte));
  CHECK(leido_como<DirectorioMandarReporte>(cuerpo_de(reporte)));
}

TEST_CASE("ReporteTextoVacioNoPasa") {
  DirectorioMandarReporte reporte = reporte_comun();
  reporte.texto.clear();
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte.texto = "\n\n";
  CHECK(no_se_escribe_mensaje(reporte));
  reporte.texto = std::string(4001, 'a');
  CHECK(no_se_escribe_mensaje(reporte));
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(cuerpo_a_mano(reporte, 3)));
  reporte.texto = std::string(4000, 'a');
  CHECK_FALSE(no_se_escribe_mensaje(reporte));
}

TEST_CASE("ReporteBanderasDeMasNoPasa") {
  DirectorioMandarReporte reporte;
  reporte.texto = "a";
  const Bytes bytes = cuerpo_de(reporte);
  for (const std::uint8_t bandera : {std::uint8_t{4}, std::uint8_t{8}, std::uint8_t{16}, std::uint8_t{32}, std::uint8_t{64}, std::uint8_t{128}, std::uint8_t{255}}) {
    Bytes malo = bytes;
    malo[41] = bandera;
    CHECK_FALSE(leido_como<DirectorioMandarReporte>(malo));
  }
  Bytes tipo_cero = bytes;
  tipo_cero[40] = 0;
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(tipo_cero));
  Bytes tipo_tres = bytes;
  tipo_tres[40] = 3;
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(tipo_tres));
  DirectorioMandarReporte con_datos = reporte_comun();
  Bytes compilacion_cero = cuerpo_de(con_datos);
  compilacion_cero[42 + 2 + con_datos.texto.size() + 6] = 0;
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(compilacion_cero));
  Bytes compilacion_tres = cuerpo_de(con_datos);
  compilacion_tres[42 + 2 + con_datos.texto.size() + 6] = 3;
  CHECK_FALSE(leido_como<DirectorioMandarReporte>(compilacion_tres));
}

TEST_CASE("ReporteMasGrandeMide37087") {
  DirectorioMandarReporte reporte = reporte_comun();
  reporte.texto = std::string(4000, 'a');
  reporte.datos->windows = std::string(64, 'w');
  reporte.datos->procesador = std::string(64, 'p');
  reporte.datos->memoria_mb = kMaximoMemoriaMb;
  std::string registro;
  for (int linea = 0; linea < 199; ++linea) {
    registro += std::string(163, 'a') + "\n";
  }
  registro += std::string(132, 'a');
  REQUIRE(registro.size() == kMaximoBytesRegistro);
  reporte.datos->registro = registro;
  reporte.contacto = std::string(128, 'c');
  const Bytes bytes = cuerpo_de(reporte);
  CHECK(bytes.size() == 37087);
  CHECK(bytes.size() <= kMaximoBytesReporte);
  const auto leido = leido_como<DirectorioMandarReporte>(bytes);
  REQUIRE(leido);
  CHECK(leido->datos->registro == registro);
  CHECK(cuerpo_de(*leido) == bytes);
}

TEST_CASE("ReporteRecibidoIdaYVuelta") {
  DirectorioReporteRecibido recibido;
  recibido.numero = 0x04030201;
  const Bytes bytes = cuerpo_de(recibido);
  CHECK(bytes == Bytes{1, 2, 3, 4});
  const auto leido = leido_como<DirectorioReporteRecibido>(bytes);
  REQUIRE(leido);
  CHECK(leido->numero == 0x04030201);
  CHECK_FALSE(leido_como<DirectorioReporteRecibido>(Bytes{1, 2, 3}));
  CHECK_FALSE(leido_como<DirectorioReporteRecibido>(Bytes{1, 2, 3, 4, 5}));
  CHECK_FALSE(leido_como<DirectorioReporteRecibido>(Bytes{0, 0, 0, 0}));
  CHECK(no_se_escribe_mensaje(DirectorioReporteRecibido{}));
}

TEST_CASE("ConsultarVeinteYNoVeintiuno") {
  DirectorioConsultarReportes consulta;
  for (std::uint8_t i = 1; i <= 20; ++i) {
    consulta.secretos.push_back(secreto_numero(i));
  }
  const Bytes bytes = cuerpo_de(consulta);
  CHECK(bytes.size() == 641);
  CHECK(bytes[0] == 20);
  CHECK(bytes[1] == 1);
  CHECK(bytes[1 + 32] == 2);
  const auto leido = leido_como<DirectorioConsultarReportes>(bytes);
  REQUIRE(leido);
  CHECK(leido->secretos == consulta.secretos);
  consulta.secretos.push_back(secreto_numero(21));
  CHECK(no_se_escribe_mensaje(consulta));
  Bytes de_21(642, 0);
  de_21[0] = 21;
  CHECK_FALSE(leido_como<DirectorioConsultarReportes>(de_21));
  CHECK(no_se_escribe_mensaje(DirectorioConsultarReportes{}));
  CHECK_FALSE(leido_como<DirectorioConsultarReportes>(Bytes{0}));
  CHECK_FALSE(leido_como<DirectorioConsultarReportes>(Bytes(bytes.begin(), bytes.end() - 1)));
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leido_como<DirectorioConsultarReportes>(de_mas));
  Bytes uno(33, 7);
  uno[0] = 1;
  const auto solo_uno = leido_como<DirectorioConsultarReportes>(uno);
  REQUIRE(solo_uno);
  CHECK(solo_uno->secretos.size() == 1);
}

TEST_CASE("EstadoDeReportesFueraDeLista") {
  DirectorioEstadoDeReportes estado;
  for (std::uint32_t i = 1; i <= 20; ++i) {
    EstadoDeUnReporte uno;
    uno.numero = i;
    uno.tipo = static_cast<std::uint8_t>(i % 3);
    uno.estado = static_cast<EstadoDeReporte>(i % 4);
    estado.reportes.push_back(uno);
  }
  const Bytes bytes = cuerpo_de(estado);
  CHECK(bytes.size() == 121);
  CHECK(bytes[0] == 20);
  const auto leido = leido_como<DirectorioEstadoDeReportes>(bytes);
  REQUIRE(leido);
  REQUIRE(leido->reportes.size() == 20);
  CHECK(leido->reportes[4].numero == 5);
  CHECK(leido->reportes[4].tipo == 2);
  CHECK(leido->reportes[4].estado == EstadoDeReporte::nuevo);
  CHECK(cuerpo_de(*leido) == bytes);
  Bytes tipo_tres = bytes;
  tipo_tres[1 + 4] = 3;
  CHECK_FALSE(leido_como<DirectorioEstadoDeReportes>(tipo_tres));
  Bytes estado_cuatro = bytes;
  estado_cuatro[1 + 5] = 4;
  CHECK_FALSE(leido_como<DirectorioEstadoDeReportes>(estado_cuatro));
  estado.reportes.push_back(EstadoDeUnReporte{});
  CHECK(no_se_escribe_mensaje(estado));
  CHECK(no_se_escribe_mensaje(DirectorioEstadoDeReportes{}));
  DirectorioEstadoDeReportes malo;
  malo.reportes.push_back(EstadoDeUnReporte{1, 3, EstadoDeReporte::nuevo});
  CHECK(no_se_escribe_mensaje(malo));
  malo.reportes[0] = EstadoDeUnReporte{1, 2, static_cast<EstadoDeReporte>(4)};
  CHECK(no_se_escribe_mensaje(malo));
  CHECK_FALSE(leido_como<DirectorioEstadoDeReportes>(Bytes{0}));
  CHECK_FALSE(leido_como<DirectorioEstadoDeReportes>(Bytes{21}));
  CHECK_FALSE(leido_como<DirectorioEstadoDeReportes>(Bytes{1, 1, 0, 0, 0, 0}));
}
