#include <array>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
#include "common/antivirus/antivirus.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"

#include <doctest/doctest.h>

namespace ventrik::antivirus {
using namespace falso;

namespace {

std::vector<ArchivoAAnalizar> tres_archivos(const Falso& f) {
  std::vector<ArchivoAAnalizar> tanda;
  for (int i = 0; i < 3; ++i) {
    const std::wstring ruta = f.trabajo.ruta + L"\\archivo_" + std::to_wstring(i) + L".dat";
    escribir_bytes(ruta, "contenido de prueba");
    tanda.push_back(ArchivoAAnalizar{ruta, 20});
  }
  return tanda;
}

}

TEST_CASE("leer_cabecera_cvd acepta una cabecera real y rechaza las rotas") {
  std::string buena =
      "ClamAV-VDB:31 Oct 2026 06-24 +0000:28170:355841:90:cf273fc641cd7a6f106c3309cf974568:AAAA:svc:1793427882";
  buena.resize(kBytesCabeceraCvd, ' ');
  const std::vector<std::uint8_t> bytes(buena.begin(), buena.end());
  const auto cab = leer_cabecera_cvd(gsl::span<const std::uint8_t>(bytes.data(), bytes.size()));
  REQUIRE(cab.has_value());
  CHECK(cab->version == 28170);
  CHECK(cab->firmas == 355841);
  CHECK(cab->fecha_s == 1793427882ull);

  std::vector<std::uint8_t> corta(100, static_cast<std::uint8_t>(' '));
  CHECK_FALSE(leer_cabecera_cvd(gsl::span<const std::uint8_t>(corta.data(), corta.size())).has_value());

  std::string mala = buena;
  mala[5] = '@';
  const std::vector<std::uint8_t> malos(mala.begin(), mala.end());
  CHECK_FALSE(leer_cabecera_cvd(gsl::span<const std::uint8_t>(malos.data(), malos.size())).has_value());
}

TEST_CASE("leer_salida_de_clamscan separa limpio, virus, topes y errores") {
  const std::vector<std::wstring> rutas = {L"C:\\a\\uno", L"C:\\a\\dos", L"C:\\a\\tres", L"C:\\a\\cuatro"};
  const std::string salida =
      "C:\\a\\uno: OK\n"
      "C:\\a\\dos: Win.Test.Algo-1 FOUND\n"
      "C:\\a\\dos: Win.Test.Algo-1 FOUND\n"
      "C:\\a\\tres: Heuristics.Limits.Exceeded.MaxFileSize FOUND\n"
      "C:\\a\\cuatro: algo ERROR\n"
      "\n"
      "----------- SCAN SUMMARY -----------\n"
      "Known viruses: 3628245\n"
      "Engine version: 1.4.6\n"
      "Scanned files: 3\n"
      "Infected files: 1\n";
  const auto leido = leer_salida_de_clamscan(salida, rutas);
  REQUIRE(leido.has_value());
  REQUIRE(leido->resultados.size() == 4);
  CHECK(leido->resultados[0].conclusion == Conclusion::limpio);
  CHECK(leido->resultados[1].conclusion == Conclusion::virus);
  CHECK(leido->resultados[1].firma == "Win.Test.Algo-1");
  CHECK(leido->resultados[2].conclusion == Conclusion::no_se_pudo);
  CHECK(leido->resultados[3].conclusion == Conclusion::no_se_pudo);
  CHECK(leido->resumen.motor == "1.4.6");
}

TEST_CASE("leer_salida_de_clamscan rechaza una conclusion para una ruta que no pidio") {
  const std::vector<std::wstring> rutas = {L"C:\\a\\uno"};
  const std::string salida =
      "C:\\a\\otro: OK\n----------- SCAN SUMMARY -----------\nKnown viruses: 1\nEngine version: 1.4.6\nScanned files: 1\n";
  CHECK_FALSE(leer_salida_de_clamscan(salida, rutas).has_value());
}

TEST_CASE("leer_salida_de_freshclam cuenta errores y detecta el enfriamiento") {
  const auto ok = leer_salida_de_freshclam("Database test passed.\nmain.cvd updated\n");
  REQUIRE(ok.has_value());
  CHECK(ok->errores == 0);
  CHECK_FALSE(ok->enfriamiento);
  const auto malo = leer_salida_de_freshclam("ERROR: no anda\nfailed with error code 429\n");
  REQUIRE(malo.has_value());
  CHECK(malo->errores == 1);
  CHECK(malo->enfriamiento);
}

TEST_CASE("argumento_con_comillas sigue las reglas de Windows") {
  CHECK(argumento_con_comillas(L"simple") == L"\"simple\"");
  CHECK(argumento_con_comillas(L"con espacio") == L"\"con espacio\"");
  CHECK(argumento_con_comillas(L"a\"b") == L"\"a\\\"b\"");
  CHECK(argumento_con_comillas(L"c:\\dir\\") == L"\"c:\\dir\\\\\"");
}

TEST_CASE("la caja se puede armar en esta PC") { CHECK(se_puede_armar_la_caja()); }

TEST_CASE("base_para_dar e instalar_base respetan la version") {
  CarpetaTemporal base(L"dar");
  escribir_base(base.ruta, kAhoraMs / 1000ull, 100);
  const auto dar = base_para_dar(base.ruta, protocolo::BaseDeVirus::principal, 50);
  REQUIRE(dar.has_value());
  CHECK(dar->cabecera.version == 100);
  CHECK_FALSE(base_para_dar(base.ruta, protocolo::BaseDeVirus::principal, 100).has_value());

  CarpetaTemporal destino(L"inst");
  const std::string nueva = cabecera_cvd(200, kAhoraMs / 1000ull);
  const std::vector<std::uint8_t> bytes(nueva.begin(), nueva.end());
  CHECK(instalar_base(destino.ruta, protocolo::BaseDeVirus::principal,
                      gsl::span<const std::uint8_t>(bytes.data(), bytes.size()), kAhoraMs));
  const std::string vieja = cabecera_cvd(150, kAhoraMs / 1000ull);
  const std::vector<std::uint8_t> bytes2(vieja.begin(), vieja.end());
  CHECK_FALSE(instalar_base(destino.ruta, protocolo::BaseDeVirus::principal,
                            gsl::span<const std::uint8_t>(bytes2.data(), bytes2.size()), kAhoraMs));
}

TEST_CASE("el analisis con el clamscan de mentira da cada conclusion") {
  Falso f;
  REQUIRE(f.listo);
  const auto entorno = f.entorno();

  struct Caso {
    const char* modo;
    Conclusion primero;
    Conclusion resto;
  };
  const Caso casos[] = {
      {"limpio", Conclusion::limpio, Conclusion::limpio},
      {"virus", Conclusion::virus, Conclusion::limpio},
      {"error", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"grande", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"encriptado", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"heuristica_y_virus", Conclusion::virus, Conclusion::limpio},
      {"saltea", Conclusion::no_se_pudo, Conclusion::limpio},
      {"firmas_pocas", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"motor_malo", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"basura", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"cae", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
      {"memoria", Conclusion::no_se_pudo, Conclusion::no_se_pudo},
  };
  for (const Caso& caso : casos) {
    CAPTURE(caso.modo);
    f.modo(caso.modo);
    const auto tanda = tres_archivos(f);
    const auto clam = clamav(f.opciones(), entorno);
    std::vector<Resultado> resultados;
    clam->analizar(tanda, resultados);
    REQUIRE(resultados.size() == 3);
    CHECK(resultados[0].conclusion == caso.primero);
    CHECK(resultados[1].conclusion == caso.resto);
    CHECK(resultados[2].conclusion == caso.resto);
  }
}

TEST_CASE("el analisis respeta el tope de tiempo") {
  Falso f;
  REQUIRE(f.listo);
  f.modo("tarda");
  const auto tanda = tres_archivos(f);
  Opciones o = f.opciones();
  o.tiempo_de_carga = std::chrono::milliseconds(500);
  const auto clam = clamav(o, f.entorno());
  std::vector<Resultado> resultados;
  const Problema p = clam->analizar(tanda, resultados);
  CHECK(p == Problema::ninguno);
  REQUIRE(resultados.size() == 3);
  for (const auto& r : resultados) {
    CHECK(r.conclusion == Conclusion::no_se_pudo);
  }
}

TEST_CASE("el analisis corta por poca memoria y por un solo nucleo en voz") {
  Falso f;
  REQUIRE(f.listo);
  f.modo("limpio");
  const auto tanda = tres_archivos(f);

  const auto poca = f.entorno(256ull * 1024 * 1024, 4, false);
  auto clam1 = clamav(f.opciones(), poca);
  std::vector<Resultado> r1;
  CHECK(clam1->analizar(tanda, r1) == Problema::sin_memoria);

  const auto nucleo = f.entorno(8ull * 1024 * 1024 * 1024, 1, true);
  auto clam2 = clamav(f.opciones(), nucleo);
  std::vector<Resultado> r2;
  CHECK(clam2->analizar(tanda, r2) == Problema::un_nucleo_en_voz);
}

TEST_CASE("un archivo de ClamAV cambiado o uno de mas no deja analizar") {
  Falso f;
  REQUIRE(f.listo);
  const auto tanda = tres_archivos(f);
  f.modo("limpio");

  SUBCASE("archivo cambiado") {
    std::ofstream(std::wstring(f.programas.ruta + L"\\clamscan.exe").c_str(), std::ios::binary | std::ios::app) << 'x';
    auto clam = clamav(f.opciones(), f.entorno());
    std::vector<Resultado> r;
    CHECK(clam->analizar(tanda, r) == Problema::huella_distinta);
  }
  SUBCASE("archivo de mas") {
    escribir_bytes(f.programas.ruta + L"\\extra.dll", "sobra");
    auto clam = clamav(f.opciones(), f.entorno());
    std::vector<Resultado> r;
    CHECK(clam->analizar(tanda, r) == Problema::sobra_archivo);
  }
}

TEST_CASE("sin base o con base vencida no se analiza") {
  Falso f;
  REQUIRE(f.listo);
  const auto tanda = tres_archivos(f);
  f.modo("limpio");

  SUBCASE("falta un cvd") {
    DeleteFileW(std::wstring(f.base.ruta + L"\\daily.cvd").c_str());
    auto clam = clamav(f.opciones(), f.entorno());
    std::vector<Resultado> r;
    CHECK(clam->analizar(tanda, r) == Problema::sin_base);
  }
  SUBCASE("base vencida") {
    escribir_base(f.base.ruta, kAhoraMs / 1000ull - 40ull * 86400ull);
    auto clam = clamav(f.opciones(), f.entorno());
    std::vector<Resultado> r;
    CHECK(clam->analizar(tanda, r) == Problema::base_vencida);
  }
}

TEST_CASE("estado refleja listo, base vieja y base vencida") {
  Falso f;
  REQUIRE(f.listo);

  auto listo = clamav(f.opciones(), f.entorno());
  CHECK(listo->estado() == protocolo::EstadoAntivirus::listo);

  escribir_base(f.base.ruta, kAhoraMs / 1000ull - 10ull * 86400ull);
  auto vieja = clamav(f.opciones(), f.entorno());
  CHECK(vieja->estado() == protocolo::EstadoAntivirus::base_vieja);

  escribir_base(f.base.ruta, kAhoraMs / 1000ull - 40ull * 86400ull);
  auto vencida = clamav(f.opciones(), f.entorno());
  CHECK(vencida->estado() == protocolo::EstadoAntivirus::base_vencida);
}

TEST_CASE("actualizar_base con el freshclam de mentira baja la base") {
  Falso f;
  REQUIRE(f.listo);
  CarpetaTemporal base(L"fresh");
  Opciones o = f.opciones();
  o.carpeta_base = base.ruta;
  crear_carpetas(o.carpeta_trabajo + L"\\fresh\\datos");
  escribir_texto(o.carpeta_trabajo + L"\\fresh\\datos\\ventrik_falso.txt", "fresh_ok");
  CHECK(actualizar_base(o) == Actualizacion::actualizada);
  CHECK(leer_cabecera_de_archivo(base.ruta + L"\\main.cvd").has_value());
}

TEST_CASE("actualizar_base avisa el enfriamiento") {
  Falso f;
  REQUIRE(f.listo);
  Opciones o = f.opciones();
  crear_carpetas(o.carpeta_trabajo + L"\\fresh\\datos");
  escribir_texto(o.carpeta_trabajo + L"\\fresh\\datos\\ventrik_falso.txt", "fresh_enfriamiento");
  CHECK(actualizar_base(o) == Actualizacion::fallo);
}

TEST_CASE("instalar_base reemplaza un .cvd que el servidor esta mandando") {
  CarpetaTemporal base(L"reemplazo");
  escribir_base(base.ruta, kAhoraMs / 1000ull, 100);
  const std::wstring ruta = base.ruta + L"\\main.cvd";
  const HANDLE manija = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(manija != INVALID_HANDLE_VALUE);
  const std::string nueva = cabecera_cvd(200, kAhoraMs / 1000ull);
  const std::vector<std::uint8_t> bytes(nueva.begin(), nueva.end());
  CHECK(instalar_base(base.ruta, protocolo::BaseDeVirus::principal,
                      gsl::span<const std::uint8_t>(bytes.data(), bytes.size()), kAhoraMs));
  std::vector<std::uint8_t> vieja(kBytesCabeceraCvd);
  DWORD leidos = 0;
  REQUIRE(ReadFile(manija, vieja.data(), static_cast<DWORD>(vieja.size()), &leidos, nullptr) != 0);
  REQUIRE(leidos == static_cast<DWORD>(vieja.size()));
  const auto cabecera_vieja = leer_cabecera_cvd(gsl::span<const std::uint8_t>(vieja.data(), vieja.size()));
  REQUIRE(cabecera_vieja);
  CHECK(cabecera_vieja->version == 100u);
  CloseHandle(manija);
  const auto instalada = leer_cabecera_de_archivo(ruta);
  REQUIRE(instalada);
  CHECK(instalada->version == 200u);
  CHECK_FALSE(existe(ruta + L".vieja"));
  CHECK_FALSE(existe(ruta + L".parte"));
}

TEST_CASE("freshclam avisa cuando ClamAV quedo viejo") {
  const auto vieja = leer_salida_de_freshclam(
      "WARNING: Your ClamAV installation is OUTDATED!\nWARNING: Local version: 1.4.6 Recommended version: 1.5.0\n");
  REQUIRE(vieja.has_value());
  CHECK(vieja->vieja);
  const auto al_dia = leer_salida_de_freshclam("daily.cvd database is up-to-date\n");
  REQUIRE(al_dia.has_value());
  CHECK_FALSE(al_dia->vieja);
  Falso f;
  REQUIRE(f.listo);
  CarpetaTemporal base(L"fresh_vieja");
  Opciones o = f.opciones();
  o.carpeta_base = base.ruta;
  crear_carpetas(o.carpeta_trabajo + L"\\fresh\\datos");
  escribir_texto(o.carpeta_trabajo + L"\\fresh\\datos\\ventrik_falso.txt", "fresh_vieja");
  bool avisa = false;
  CHECK(actualizar_base(o, &avisa) == Actualizacion::actualizada);
  CHECK(avisa);
}

TEST_CASE("estado dice sin memoria en una PC que no tiene la memoria para analizar") {
  Falso f;
  REQUIRE(f.listo);
  Entorno chica = f.entorno();
  chica.memoria_total = []() -> std::uint64_t { return 1024ull * 1024 * 1024; };
  CHECK(clamav(f.opciones(), chica)->estado() == protocolo::EstadoAntivirus::sin_memoria);
  CHECK(clamav(f.opciones(), f.entorno())->estado() == protocolo::EstadoAntivirus::listo);
}

namespace {

Opciones opciones_reales(const std::wstring& carpeta_base, const std::wstring& trabajo) {
  Opciones o;
  o.clamav = Programas{carpeta_clamav_real(), huellas_de_clamav()};
  o.carpeta_base = carpeta_base;
  o.carpeta_trabajo = trabajo;
  o.techo_de_memoria = 3ull * 1024 * 1024 * 1024;
  return o;
}

}

TEST_CASE("ClamAV real da limpio un archivo comun con la base oficial" * doctest::timeout(120)) {
  if (!hay_clamav_real()) {
    MESSAGE("Sin ClamAV real ni base oficial: se saltea");
    return;
  }
  CarpetaTemporal trabajo(L"real_limpio");
  const std::wstring archivo = trabajo.ruta + L"\\comun.txt";
  escribir_bytes(archivo, "un documento de texto cualquiera para la prueba");
  const std::vector<ArchivoAAnalizar> tanda = {ArchivoAAnalizar{archivo, 47}};
  const auto clam = clamav(opciones_reales(base_oficial(), trabajo.ruta), entorno_de_la_pc(nullptr));
  std::vector<Resultado> r;
  const Problema p = clam->analizar(tanda, r);
  CHECK(p == Problema::ninguno);
  REQUIRE(r.size() == 1);
  CHECK(r[0].conclusion == Conclusion::limpio);
}

TEST_CASE("ClamAV real bloquea un archivo con una firma de prueba propia" * doctest::timeout(120)) {
  if (!hay_clamav_real()) {
    MESSAGE("Sin ClamAV real ni base oficial: se saltea");
    return;
  }
  CarpetaTemporal base(L"real_firma");
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    const std::wstring origen = base_oficial() + L"\\" + nombre;
    const std::wstring destino = base.ruta + L"\\" + nombre;
    if (CreateHardLinkW(destino.c_str(), origen.c_str(), nullptr) == 0) {
      CopyFileW(origen.c_str(), destino.c_str(), FALSE);
    }
  }
  escribir_texto(base.ruta + L"\\prueba.ndb",
                 "Ventrik.Prueba.Firma-1:0:*:76656e7472696b2d6669726d612d64652d707275656261\n");

  CarpetaTemporal trabajo(L"real_firma_t");
  const std::wstring malo = trabajo.ruta + L"\\malo.txt";
  escribir_bytes(malo, "esto trae ventrik-firma-de-prueba adentro");
  const std::wstring bueno = trabajo.ruta + L"\\bueno.txt";
  escribir_bytes(bueno, "esto es inofensivo");
  const std::vector<ArchivoAAnalizar> tanda = {ArchivoAAnalizar{malo, 41}, ArchivoAAnalizar{bueno, 18}};

  Opciones o = opciones_reales(base.ruta, trabajo.ruta);
  o.solo_base_oficial = false;
  o.minimo_firmas = 0;
  const auto clam = clamav(o, entorno_de_la_pc(nullptr));
  std::vector<Resultado> r;
  const Problema p = clam->analizar(tanda, r);
  CHECK(p == Problema::ninguno);
  REQUIRE(r.size() == 2);
  CHECK(r[0].conclusion == Conclusion::virus);
  CHECK(r[0].firma.find("Ventrik.Prueba.Firma") != std::string::npos);
  CHECK(r[1].conclusion == Conclusion::limpio);
}

}
