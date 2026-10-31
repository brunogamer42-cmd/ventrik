#include <array>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include <mbedtls/sha256.h>

#include "common/antivirus/antivirus.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"

#include <doctest/doctest.h>

namespace ventrik::antivirus {
namespace {

constexpr std::uint64_t kAhoraMs = 1767225600000ull;

std::wstring carpeta_del_exe() {
  wchar_t ruta[MAX_PATH] = {};
  const DWORD largo = GetModuleFileNameW(nullptr, ruta, MAX_PATH);
  const std::wstring exe(ruta, largo);
  const std::size_t barra = exe.find_last_of(L"\\/");
  return barra == std::wstring::npos ? std::wstring() : exe.substr(0, barra);
}

void escribir_bytes(const std::wstring& ruta, const std::string& datos) {
  std::ofstream salida(ruta.c_str(), std::ios::binary | std::ios::trunc);
  salida.write(datos.data(), static_cast<std::streamsize>(datos.size()));
}

void escribir_texto(const std::wstring& ruta, const std::string& texto) { escribir_bytes(ruta, texto); }

std::optional<std::array<std::uint8_t, 32>> sha256_de(const std::wstring& ruta) {
  std::ifstream entrada(ruta.c_str(), std::ios::binary);
  if (!entrada) {
    return std::nullopt;
  }
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  std::array<char, 65536> bloque{};
  while (entrada) {
    entrada.read(bloque.data(), static_cast<std::streamsize>(bloque.size()));
    const std::streamsize leidos = entrada.gcount();
    if (leidos > 0) {
      mbedtls_sha256_update(&ctx, reinterpret_cast<const unsigned char*>(bloque.data()),
                            static_cast<std::size_t>(leidos));
    }
  }
  std::array<std::uint8_t, 32> salida{};
  mbedtls_sha256_finish(&ctx, salida.data());
  mbedtls_sha256_free(&ctx);
  return salida;
}

bool copiar(const std::wstring& origen, const std::wstring& destino) {
  return CopyFileW(origen.c_str(), destino.c_str(), FALSE) != 0;
}

void borrar_recursivo(const std::wstring& carpeta) {
  WIN32_FIND_DATAW dato{};
  const HANDLE h = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      const std::wstring nombre = dato.cFileName;
      if (nombre == L"." || nombre == L"..") {
        continue;
      }
      const std::wstring ruta = carpeta + L"\\" + nombre;
      if ((dato.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        borrar_recursivo(ruta);
      } else {
        SetFileAttributesW(ruta.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(ruta.c_str());
      }
    } while (FindNextFileW(h, &dato) != 0);
    FindClose(h);
  }
  RemoveDirectoryW(carpeta.c_str());
}

struct CarpetaTemporal {
  std::wstring ruta;
  explicit CarpetaTemporal(const std::wstring& etiqueta) {
    std::array<wchar_t, MAX_PATH> base{};
    GetTempPathW(static_cast<DWORD>(base.size()), base.data());
    static LONG contador = 0;
    ruta = std::wstring(base.data()) + L"ventrik_av_" + etiqueta + L"_" +
           std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(InterlockedIncrement(&contador));
    crear_carpetas(ruta);
  }
  ~CarpetaTemporal() { borrar_recursivo(ruta); }
  CarpetaTemporal(const CarpetaTemporal&) = delete;
  CarpetaTemporal& operator=(const CarpetaTemporal&) = delete;
};

std::string cabecera_cvd(std::uint32_t version, std::uint64_t fecha_s) {
  std::string c = "ClamAV-VDB:01 Jan 2026 00-00 +0000:" + std::to_string(version) +
                  ":5000000:90:00112233445566778899aabbccddeeff:AAAA:prueba:" + std::to_string(fecha_s);
  c.resize(512, ' ');
  c.append(2048, 'x');
  return c;
}

void escribir_base(const std::wstring& carpeta, std::uint64_t fecha_s, std::uint32_t version = 100) {
  crear_carpetas(carpeta);
  escribir_bytes(carpeta + L"\\main.cvd", cabecera_cvd(version, fecha_s));
  escribir_bytes(carpeta + L"\\daily.cvd", cabecera_cvd(version, fecha_s));
  escribir_bytes(carpeta + L"\\bytecode.cvd", cabecera_cvd(version, fecha_s));
}

struct Falso {
  CarpetaTemporal programas{L"prog"};
  CarpetaTemporal base{L"base"};
  CarpetaTemporal trabajo{L"trab"};
  std::array<HuellaFija, 2> huellas{};
  bool listo = false;

  Falso() {
    const std::wstring origen = carpeta_del_exe() + L"\\clamav_falso.exe";
    const std::wstring clamscan = programas.ruta + L"\\clamscan.exe";
    const std::wstring freshclam = programas.ruta + L"\\freshclam.exe";
    if (!copiar(origen, clamscan) || !copiar(origen, freshclam)) {
      return;
    }
    const auto h1 = sha256_de(clamscan);
    const auto h2 = sha256_de(freshclam);
    if (!h1 || !h2) {
      return;
    }
    huellas[0] = HuellaFija{L"clamscan.exe", *h1};
    huellas[1] = HuellaFija{L"freshclam.exe", *h2};
    escribir_base(base.ruta, kAhoraMs / 1000ull);
    listo = true;
  }

  Opciones opciones() const {
    Opciones o;
    o.clamav = Programas{programas.ruta, gsl::span<const HuellaFija>(huellas.data(), huellas.size())};
    o.carpeta_base = base.ruta;
    o.carpeta_trabajo = trabajo.ruta;
    o.tiempo_de_carga = std::chrono::milliseconds(10000);
    o.tiempo_por_mib = std::chrono::milliseconds(50);
    o.espera_por_memoria = std::chrono::minutes(0);
    o.espera_por_voz = std::chrono::minutes(0);
    o.techo_de_memoria = 128ull * 1024 * 1024;
    o.minimo_firmas = 1000000;
    o.motor_esperado = "9.9.9-falso";
    return o;
  }

  Entorno entorno(std::uint64_t memoria = 8ull * 1024 * 1024 * 1024, unsigned nucleos = 4, bool voz = false) const {
    Entorno e;
    e.memoria_libre = [memoria]() { return memoria; };
    e.memoria_total = []() -> std::uint64_t { return 16ull * 1024 * 1024 * 1024; };
    e.nucleos = [nucleos]() { return nucleos; };
    e.alguien_en_la_voz = [voz]() { return voz; };
    e.ahora_ms = []() -> std::uint64_t { return kAhoraMs; };
    return e;
  }

  void modo(const std::string& m) const { escribir_texto(trabajo.ruta + L"\\ventrik_falso.txt", m); }
};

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

namespace {

bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring ruta_absoluta(const std::wstring& ruta) {
  wchar_t completa[MAX_PATH] = {};
  const DWORD largo = GetFullPathNameW(ruta.c_str(), MAX_PATH, completa, nullptr);
  return largo > 0 && largo < MAX_PATH ? std::wstring(completa, largo) : ruta;
}

std::wstring carpeta_clamav_real() { return carpeta_del_exe() + L"\\clamav"; }

std::wstring base_oficial() { return ruta_absoluta(carpeta_del_exe() + L"\\..\\..\\base_de_virus"); }

bool hay_clamav_real() {
  return existe(carpeta_clamav_real() + L"\\clamscan.exe") && existe(base_oficial() + L"\\main.cvd");
}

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
