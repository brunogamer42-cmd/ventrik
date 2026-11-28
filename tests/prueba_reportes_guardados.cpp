#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include <doctest/doctest.h>

#include "client/reportes_guardados.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_reportes.h"

using ventrik::cliente::EstadoLocalDeReporte;
using ventrik::cliente::ReporteGuardado;
using ventrik::protocolo::EstadoDeReporte;
using ventrik::protocolo::TipoDeReporte;

namespace {
using Secreto = std::array<std::uint8_t, ventrik::protocolo::kBytesSecretoDeReporte>;
using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kCabecera = 7;
constexpr std::size_t kFijo = 50;

Secreto secreto_de(std::uint8_t semilla) {
  Secreto secreto{};
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(semilla + 3 * i);
  }
  return secreto;
}

Bytes cuerpo_de(const Secreto& secreto, TipoDeReporte tipo, std::uint64_t prueba = 0) {
  ventrik::protocolo::DirectorioMandarReporte mensaje;
  mensaje.secreto = secreto;
  mensaje.prueba_de_trabajo = prueba;
  mensaje.tipo = tipo;
  mensaje.texto = "Se corta la voz al abrir el canal";
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

ReporteGuardado pendiente(std::uint8_t semilla, TipoDeReporte tipo = TipoDeReporte::algo_anda_mal) {
  ReporteGuardado reporte;
  reporte.estado = EstadoLocalDeReporte::pendiente;
  reporte.secreto = secreto_de(semilla);
  reporte.tipo = tipo;
  reporte.creado_ms = 1000u + semilla;
  reporte.intentos = 2;
  reporte.numero = 0;
  reporte.ultimo_estado = EstadoDeReporte::desconocido;
  reporte.cuerpo = cuerpo_de(reporte.secreto, tipo);
  return reporte;
}

ReporteGuardado enviado(std::uint8_t semilla) {
  ReporteGuardado reporte;
  reporte.estado = EstadoLocalDeReporte::enviado;
  reporte.secreto = secreto_de(semilla);
  reporte.tipo = TipoDeReporte::algo_anda_mal;
  reporte.creado_ms = 1000u + semilla;
  reporte.intentos = 1;
  reporte.numero = 100u + semilla;
  reporte.ultimo_estado = static_cast<EstadoDeReporte>(2);
  return reporte;
}

bool son_iguales(const ReporteGuardado& a, const ReporteGuardado& b) {
  return a.estado == b.estado && a.secreto == b.secreto && a.tipo == b.tipo && a.creado_ms == b.creado_ms &&
         a.intentos == b.intentos && a.numero == b.numero && a.ultimo_estado == b.ultimo_estado &&
         a.cuerpo == b.cuerpo;
}

bool tiene(const std::vector<ReporteGuardado>& reportes, std::uint8_t semilla) {
  const Secreto secreto = secreto_de(semilla);
  return std::any_of(reportes.begin(), reportes.end(),
                     [&secreto](const ReporteGuardado& reporte) { return reporte.secreto == secreto; });
}

std::optional<std::vector<ReporteGuardado>> leer(const Bytes& bytes) {
  return ventrik::cliente::leer_reportes_guardados(bytes);
}

std::wstring carpeta_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_reportes_guardados_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
         nombre;
}

void limpiar(const std::wstring& carpeta) {
  DeleteFileW((carpeta + L"\\reportes.dat").c_str());
  RemoveDirectoryW(carpeta.c_str());
}
}

TEST_CASE("ReportesGuardadosIdaYVuelta") {
  const std::vector<ReporteGuardado> reportes = {pendiente(1), enviado(2),
                                                  pendiente(3, static_cast<TipoDeReporte>(2))};
  const Bytes bytes = ventrik::cliente::armar_reportes_guardados(reportes);
  REQUIRE(!bytes.empty());
  CHECK(bytes[0] == 0x56);
  CHECK(bytes[1] == 0x4B);
  CHECK(bytes[2] == 0x52);
  CHECK(bytes[3] == 0x50);
  CHECK(bytes[4] == 1);
  CHECK(bytes[5] == 0);
  CHECK(bytes[6] == 3);
  CHECK(bytes.size() == kCabecera + 3 * kFijo + reportes[0].cuerpo.size() + reportes[2].cuerpo.size());
  CHECK(bytes.size() <= ventrik::cliente::kMaximoArchivoReportes);
  const auto leidos = leer(bytes);
  REQUIRE(leidos);
  REQUIRE(leidos->size() == 3);
  for (std::size_t i = 0; i < reportes.size(); ++i) {
    CHECK(son_iguales((*leidos)[i], reportes[i]));
  }
  CHECK(ventrik::cliente::armar_reportes_guardados(*leidos) == bytes);
  const Bytes vacio = ventrik::cliente::armar_reportes_guardados({});
  CHECK(vacio.size() == kCabecera);
  const auto leido_vacio = leer(vacio);
  REQUIRE(leido_vacio);
  CHECK(leido_vacio->empty());
  const std::wstring carpeta = carpeta_de_prueba(L"ida");
  CHECK(ventrik::cliente::cargar_reportes(carpeta).empty());
  REQUIRE(ventrik::cliente::guardar_reportes(carpeta, reportes));
  const auto de_disco = ventrik::cliente::cargar_reportes(carpeta);
  REQUIRE(de_disco.size() == 3);
  for (std::size_t i = 0; i < reportes.size(); ++i) {
    CHECK(son_iguales(de_disco[i], reportes[i]));
  }
  limpiar(carpeta);
}

TEST_CASE("VeintiunReportesDescartaElMasViejo") {
  std::vector<ReporteGuardado> reportes;
  for (std::uint8_t i = 0; i < 20; ++i) {
    reportes.push_back(enviado(static_cast<std::uint8_t>(10 + i)));
  }
  ventrik::cliente::agregar_reporte(reportes, pendiente(90));
  CHECK(reportes.size() == 20);
  CHECK_FALSE(tiene(reportes, 10));
  CHECK(tiene(reportes, 11));
  CHECK(tiene(reportes, 29));
  CHECK(tiene(reportes, 90));
  CHECK(reportes.back().secreto == secreto_de(90));
  ventrik::cliente::agregar_reporte(reportes, pendiente(91));
  CHECK(reportes.size() == 20);
  CHECK_FALSE(tiene(reportes, 11));
  CHECK(tiene(reportes, 91));
  std::vector<ReporteGuardado> pocos;
  ventrik::cliente::agregar_reporte(pocos, pendiente(1));
  ventrik::cliente::agregar_reporte(pocos, enviado(2));
  CHECK(pocos.size() == 2);
}

TEST_CASE("DescartaPrimeroEnviados") {
  std::vector<ReporteGuardado> reportes;
  for (std::uint8_t i = 0; i < 19; ++i) {
    reportes.push_back(pendiente(static_cast<std::uint8_t>(10 + i)));
  }
  ReporteGuardado ultimo = enviado(200);
  ultimo.creado_ms = 999999;
  reportes.push_back(ultimo);
  ventrik::cliente::agregar_reporte(reportes, pendiente(90));
  CHECK(reportes.size() == 20);
  CHECK_FALSE(tiene(reportes, 200));
  for (std::uint8_t i = 0; i < 19; ++i) {
    CHECK(tiene(reportes, static_cast<std::uint8_t>(10 + i)));
  }
  CHECK(tiene(reportes, 90));
  ventrik::cliente::agregar_reporte(reportes, pendiente(91));
  CHECK(reportes.size() == 20);
  CHECK_FALSE(tiene(reportes, 10));
  CHECK(tiene(reportes, 11));
  CHECK(tiene(reportes, 90));
  CHECK(tiene(reportes, 91));
}

TEST_CASE("PendienteConCuerpoRotoSeDescarta") {
  ReporteGuardado roto = pendiente(2);
  roto.cuerpo = {1, 2, 3};
  ReporteGuardado vacio = pendiente(3);
  vacio.cuerpo.clear();
  ReporteGuardado de_otro_secreto = pendiente(4);
  de_otro_secreto.cuerpo = cuerpo_de(secreto_de(99), TipoDeReporte::algo_anda_mal);
  ReporteGuardado de_otro_tipo = pendiente(5);
  de_otro_tipo.cuerpo = cuerpo_de(de_otro_tipo.secreto, static_cast<TipoDeReporte>(2));
  ReporteGuardado cortado = pendiente(6);
  cortado.cuerpo.resize(cortado.cuerpo.size() - 1);
  const std::vector<ReporteGuardado> reportes = {pendiente(1), roto, vacio, de_otro_secreto, de_otro_tipo, cortado,
                                                  enviado(7)};
  const auto bytes = ventrik::cliente::armar_reportes_guardados(reportes);
  REQUIRE(!bytes.empty());
  const auto leidos = leer(bytes);
  REQUIRE(leidos);
  REQUIRE(leidos->size() == 2);
  CHECK(son_iguales((*leidos)[0], reportes[0]));
  CHECK(son_iguales((*leidos)[1], reportes[6]));
  const auto ninguno = leer(ventrik::cliente::armar_reportes_guardados({roto}));
  REQUIRE(ninguno);
  CHECK(ninguno->empty());
}

TEST_CASE("PendienteConPruebaDistintaDeCeroSeDescarta") {
  ReporteGuardado con_prueba = pendiente(2);
  con_prueba.cuerpo = cuerpo_de(con_prueba.secreto, con_prueba.tipo, 5);
  const auto bytes = ventrik::cliente::armar_reportes_guardados({pendiente(1), con_prueba, pendiente(3)});
  REQUIRE(!bytes.empty());
  const auto leidos = leer(bytes);
  REQUIRE(leidos);
  REQUIRE(leidos->size() == 2);
  CHECK((*leidos)[0].secreto == secreto_de(1));
  CHECK((*leidos)[1].secreto == secreto_de(3));
}

TEST_CASE("EnviadoSinCuerpo") {
  ReporteGuardado con_cuerpo = enviado(2);
  con_cuerpo.cuerpo = cuerpo_de(con_cuerpo.secreto, con_cuerpo.tipo);
  const auto bytes = ventrik::cliente::armar_reportes_guardados({con_cuerpo});
  REQUIRE(!bytes.empty());
  CHECK(bytes.size() == kCabecera + kFijo);
  const auto leidos = leer(bytes);
  REQUIRE(leidos);
  REQUIRE(leidos->size() == 1);
  CHECK((*leidos)[0].cuerpo.empty());
  CHECK((*leidos)[0].numero == 102);
  CHECK((*leidos)[0].estado == EstadoLocalDeReporte::enviado);
  Bytes con_largo = bytes;
  con_largo[kCabecera + 48] = 3;
  con_largo.push_back(1);
  con_largo.push_back(2);
  con_largo.push_back(3);
  CHECK_FALSE(leer(con_largo));
}

TEST_CASE("ReportesConSecretoRepetidoNoSeLeen") {
  ReporteGuardado primero = pendiente(1);
  ReporteGuardado segundo = pendiente(1);
  segundo.creado_ms = 5;
  const auto dos_pendientes = ventrik::cliente::armar_reportes_guardados({primero, segundo});
  REQUIRE(!dos_pendientes.empty());
  CHECK_FALSE(leer(dos_pendientes));
  ReporteGuardado mismo_enviado = enviado(1);
  const auto mezclados = ventrik::cliente::armar_reportes_guardados({pendiente(1), mismo_enviado});
  REQUIRE(!mezclados.empty());
  CHECK_FALSE(leer(mezclados));
  const auto distintos = ventrik::cliente::armar_reportes_guardados({pendiente(1), pendiente(2)});
  REQUIRE(!distintos.empty());
  CHECK(leer(distintos));
  const std::wstring carpeta = carpeta_de_prueba(L"repetido");
  REQUIRE(ventrik::cliente::guardar_reportes(carpeta, {primero, segundo}));
  CHECK(ventrik::cliente::cargar_reportes(carpeta).empty());
  limpiar(carpeta);
}

TEST_CASE("IntentosNoDanLaVuelta") {
  ReporteGuardado muchos = pendiente(1);
  muchos.intentos = 255;
  ReporteGuardado ninguno = pendiente(2);
  ninguno.intentos = 0;
  const auto bytes = ventrik::cliente::armar_reportes_guardados({muchos, ninguno});
  REQUIRE(!bytes.empty());
  CHECK(bytes[kCabecera + 42] == 255);
  const auto leidos = leer(bytes);
  REQUIRE(leidos);
  REQUIRE(leidos->size() == 2);
  CHECK((*leidos)[0].intentos == 255);
  CHECK((*leidos)[1].intentos == 0);
  std::vector<ReporteGuardado> reportes = {muchos};
  ventrik::cliente::agregar_reporte(reportes, pendiente(3));
  CHECK(reportes[0].intentos == 255);
  CHECK(reportes[1].intentos == 2);
}

TEST_CASE("ArchivoDeMasDelTopeNoSeLee") {
  const auto bytes = ventrik::cliente::armar_reportes_guardados({pendiente(1), enviado(2)});
  REQUIRE(!bytes.empty());
  CHECK(leer(bytes));
  CHECK_FALSE(leer({}));
  CHECK_FALSE(leer(Bytes(ventrik::cliente::kMaximoArchivoReportes + 1, 0)));
  Bytes marca = bytes;
  marca[0] = 0x57;
  CHECK_FALSE(leer(marca));
  Bytes formato = bytes;
  formato[4] = 2;
  CHECK_FALSE(leer(formato));
  Bytes veintiuno = bytes;
  veintiuno[6] = 21;
  CHECK_FALSE(leer(veintiuno));
  Bytes de_mas = bytes;
  de_mas[6] = 3;
  CHECK_FALSE(leer(de_mas));
  Bytes con_cola = bytes;
  con_cola.push_back(0);
  CHECK_FALSE(leer(con_cola));
  Bytes cortado = bytes;
  cortado.pop_back();
  CHECK_FALSE(leer(cortado));
  Bytes estado_raro = bytes;
  estado_raro[kCabecera] = 3;
  CHECK_FALSE(leer(estado_raro));
  Bytes tipo_raro = bytes;
  tipo_raro[kCabecera + 33] = 3;
  CHECK_FALSE(leer(tipo_raro));
  Bytes ultimo_raro = bytes;
  ultimo_raro[kCabecera + 47] = 4;
  CHECK_FALSE(leer(ultimo_raro));
  Bytes largo_enorme = bytes;
  largo_enorme[kCabecera + 48] = 0x01;
  largo_enorme[kCabecera + 49] = 0xA0;
  CHECK_FALSE(leer(largo_enorme));
  std::vector<ReporteGuardado> veintiuno_armados;
  for (std::uint8_t i = 0; i < 21; ++i) {
    veintiuno_armados.push_back(enviado(i));
  }
  CHECK(ventrik::cliente::armar_reportes_guardados(veintiuno_armados).empty());
  ReporteGuardado enorme = pendiente(1);
  enorme.cuerpo.assign(ventrik::protocolo::kMaximoBytesReporte + 1, 0);
  CHECK(ventrik::cliente::armar_reportes_guardados({enorme}).empty());
  const std::wstring carpeta = carpeta_de_prueba(L"tope");
  CHECK_FALSE(ventrik::cliente::guardar_reportes(carpeta, {enorme}));
  limpiar(carpeta);
}
