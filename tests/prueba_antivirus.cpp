#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include "antivirus_falso.h"
#include "common/antivirus/antivirus.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"
#include "common/proceso.h"
#include "junta.h"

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

bool carpeta_vacia(const std::wstring& carpeta) {
  WIN32_FIND_DATAW datos{};
  const HANDLE h = FindFirstFileW((carpeta + L"\\*").c_str(), &datos);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  bool vacia = true;
  do {
    const std::wstring nombre = datos.cFileName;
    vacia = nombre == L"." || nombre == L"..";
  } while (vacia && FindNextFileW(h, &datos) != 0);
  FindClose(h);
  return vacia;
}

std::string a_texto(const std::vector<std::uint8_t>& bytes) {
  std::string texto;
  texto.reserve(bytes.size());
  for (const std::uint8_t b : bytes) {
    texto.push_back(static_cast<char>(b));
  }
  return texto;
}

DWORD aplicar_sddl(const std::wstring& carpeta, const wchar_t* sddl, SECURITY_INFORMATION que) {
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &descriptor, nullptr) == 0) {
    return ERROR_INVALID_DATA;
  }
  PACL lista = nullptr;
  BOOL presente = FALSE;
  BOOL por_defecto = FALSE;
  const bool es_dacl = (que & DACL_SECURITY_INFORMATION) != 0;
  const bool leida = es_dacl ? GetSecurityDescriptorDacl(descriptor, &presente, &lista, &por_defecto) != 0
                             : GetSecurityDescriptorSacl(descriptor, &presente, &lista, &por_defecto) != 0;
  std::wstring copia = carpeta;
  const DWORD resultado = !leida || presente == FALSE ? ERROR_INVALID_DATA
                          : es_dacl ? SetNamedSecurityInfoW(&copia[0], SE_FILE_OBJECT, que, nullptr, nullptr, lista, nullptr)
                                    : SetNamedSecurityInfoW(&copia[0], SE_FILE_OBJECT, que, nullptr, nullptr, nullptr, lista);
  LocalFree(descriptor);
  return resultado;
}

std::wstring seguridad_de(const std::wstring& ruta) {
  const SECURITY_INFORMATION que =
      static_cast<SECURITY_INFORMATION>(DACL_SECURITY_INFORMATION) |
      (es_windows_xp() ? 0u : static_cast<SECURITY_INFORMATION>(LABEL_SECURITY_INFORMATION));
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (GetNamedSecurityInfoW(ruta.c_str(), SE_FILE_OBJECT, que, nullptr, nullptr, nullptr, nullptr, &descriptor) !=
      ERROR_SUCCESS) {
    return L"?";
  }
  wchar_t* texto = nullptr;
  const bool bien =
      ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1, que, &texto, nullptr) != 0;
  const std::wstring resultado = bien ? std::wstring(texto) : std::wstring(L"?");
  LocalFree(texto);
  LocalFree(descriptor);
  return resultado;
}

std::vector<std::uint8_t> a_bytes(const std::string& texto) {
  std::vector<std::uint8_t> bytes;
  bytes.reserve(texto.size());
  for (const char c : texto) {
    bytes.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(c)));
  }
  return bytes;
}

std::vector<std::uint8_t> con_campo(const std::vector<std::uint8_t>& cvd, std::size_t campo, const std::string& valor) {
  std::string texto = a_texto(std::vector<std::uint8_t>(cvd.begin(), cvd.begin() + kBytesCabeceraCvd));
  texto.erase(texto.find_last_not_of(' ') + 1);
  std::vector<std::string> campos;
  std::size_t inicio = 0;
  for (std::size_t i = 0; i < 8; ++i) {
    const std::size_t fin = texto.find(':', inicio);
    REQUIRE(fin != std::string::npos);
    campos.push_back(texto.substr(inicio, fin - inicio));
    inicio = fin + 1;
  }
  campos.push_back(texto.substr(inicio));
  campos.at(campo) = valor;
  std::string nueva = campos.front();
  for (std::size_t i = 1; i < campos.size(); ++i) {
    nueva += ":" + campos[i];
  }
  REQUIRE(nueva.size() <= kBytesCabeceraCvd);
  nueva.resize(kBytesCabeceraCvd, ' ');
  auto resultado = a_bytes(nueva);
  resultado.insert(resultado.end(), cvd.begin() + kBytesCabeceraCvd, cvd.end());
  return resultado;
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
  CHECK(ok->primer_error.empty());
  const auto cert = leer_salida_de_freshclam(
      "WARNING: Download failed (43)\nERROR:   Failed to open system certificate store.\nERROR: Update failed.\n");
  REQUIRE(cert.has_value());
  CHECK(cert->errores == 2);
  CHECK(cert->primer_error == "Failed to open system certificate store.");
  const auto raro = leer_salida_de_freshclam(std::string("LibClamAV Error: a") + static_cast<char>(0xC3) +
                                             static_cast<char>(0xB1) + "o\t" + std::string(300, 'x') + "\n");
  REQUIRE(raro.has_value());
  CHECK(raro->primer_error.size() == 200u);
  CHECK(raro->primer_error.rfind("a??o?x", 0) == 0);
}

TEST_CASE("argumento_con_comillas sigue las reglas de Windows") {
  CHECK(argumento_con_comillas(L"simple") == L"\"simple\"");
  CHECK(argumento_con_comillas(L"con espacio") == L"\"con espacio\"");
  CHECK(argumento_con_comillas(L"a\"b") == L"\"a\\\"b\"");
  CHECK(argumento_con_comillas(L"c:\\dir\\") == L"\"c:\\dir\\\\\"");
}

TEST_CASE("la caja se puede armar en esta PC") { CHECK(se_puede_armar_la_caja()); }

TEST_CASE("base_para_dar respeta la version y un cvd falso no se instala") {
  CarpetaTemporal base(L"dar");
  escribir_base(base.ruta, kAhoraMs / 1000ull, 100);
  const auto dar = base_para_dar(base.ruta, protocolo::BaseDeVirus::principal, 50);
  REQUIRE(dar.has_value());
  CHECK(dar->cabecera.version == 100);
  CHECK_FALSE(base_para_dar(base.ruta, protocolo::BaseDeVirus::principal, 100).has_value());

  CarpetaTemporal destino(L"inst");
  const auto bytes = a_bytes(cabecera_cvd(200, kAhoraMs / 1000ull));
  CHECK_FALSE(instalar_base(destino.ruta, protocolo::BaseDeVirus::principal, bytes, kAhoraMs));
  CHECK_FALSE(existe(destino.ruta + L"\\main.cvd"));
}

TEST_CASE("verificar_cvd acepta los tres .cvd oficiales y rechaza el tipo equivocado") {
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  struct Caso {
    const wchar_t* archivo;
    protocolo::BaseDeVirus cual;
    const char* info;
  };
  const Caso casos[] = {{L"main.cvd", protocolo::BaseDeVirus::principal, "main.info"},
                        {L"daily.cvd", protocolo::BaseDeVirus::diaria, "daily.info"},
                        {L"bytecode.cvd", protocolo::BaseDeVirus::bytecode, "bytecode.info"}};
  for (const Caso& caso : casos) {
    CAPTURE(caso.info);
    const std::wstring ruta = base_oficial() + L"\\" + caso.archivo;
    const auto bytes = leer_bytes(ruta);
    REQUIRE(bytes.size() > kBytesCabeceraCvd);
    const auto cabecera = verificar_cvd(bytes, caso.cual);
    REQUIRE(cabecera);
    const auto directa = leer_cabecera_de_archivo(ruta);
    REQUIRE(directa);
    CHECK(cabecera->version == directa->version);
    CHECK(verificar_cvd_de_archivo(ruta, caso.cual).has_value());
    const auto info = base_dentro_del_cvd(gsl::span<const std::uint8_t>(bytes).subspan(kBytesCabeceraCvd));
    REQUIRE(info);
    CHECK(info->nombre == caso.info);
    for (const Caso& otro : casos) {
      if (otro.cual != caso.cual) {
        CHECK_FALSE(verificar_cvd(bytes, otro.cual).has_value());
        CHECK_FALSE(verificar_cvd_de_archivo(ruta, otro.cual).has_value());
      }
    }
  }
  CHECK_FALSE(verificar_cvd_de_archivo(base_oficial() + L"\\no_existe.cvd", protocolo::BaseDeVirus::principal));
}

TEST_CASE("verificar_cvd rechaza un .cvd oficial tocado en un byte del contenido, del MD5 o de la firma") {
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  const auto original = leer_bytes(base_oficial() + L"\\bytecode.cvd");
  REQUIRE(original.size() > kBytesCabeceraCvd + 100);
  const auto cual = protocolo::BaseDeVirus::bytecode;
  REQUIRE(verificar_cvd(original, cual));
  const auto cabecera = leer_cabecera_cvd(gsl::span<const std::uint8_t>(original).first(kBytesCabeceraCvd));
  REQUIRE(cabecera);

  CHECK(firma_de_cvd_valida(cabecera->firma, cabecera->md5));
  auto otro_md5 = cabecera->md5;
  otro_md5.back() ^= 0x01;
  CHECK_FALSE(firma_de_cvd_valida(cabecera->firma, otro_md5));
  CHECK_FALSE(firma_de_cvd_valida("", cabecera->md5));
  CHECK_FALSE(firma_de_cvd_valida(cabecera->firma + "=", cabecera->md5));

  const auto cambiado = [&original](std::size_t pos, std::uint8_t nuevo) {
    auto copia = original;
    copia[pos] = nuevo;
    return copia;
  };
  const auto ultimo_tocado = cambiado(original.size() - 1, static_cast<std::uint8_t>(original.back() ^ 0x01));
  CHECK_FALSE(verificar_cvd(ultimo_tocado, cual));
  CHECK_FALSE(verificar_cvd(
      cambiado(kBytesCabeceraCvd + 100, static_cast<std::uint8_t>(original[kBytesCabeceraCvd + 100] ^ 0x01)), cual));

  const std::string texto = a_texto(std::vector<std::uint8_t>(original.begin(), original.begin() + kBytesCabeceraCvd));
  std::string md5_hex;
  for (const std::uint8_t b : cabecera->md5) {
    md5_hex.push_back("0123456789abcdef"[b >> 4]);
    md5_hex.push_back("0123456789abcdef"[b & 0x0F]);
  }
  const auto pos_md5 = texto.find(md5_hex);
  REQUIRE(pos_md5 != std::string::npos);
  CHECK_FALSE(verificar_cvd(cambiado(pos_md5, texto[pos_md5] == '0' ? '1' : '0'), cual));
  const auto pos_firma = texto.find(cabecera->firma);
  REQUIRE(pos_firma != std::string::npos);
  CHECK_FALSE(verificar_cvd(cambiado(pos_firma, texto[pos_firma] == 'a' ? 'b' : 'a'), cual));

  CarpetaTemporal carpeta(L"cvd_tocado");
  escribir_bytes(carpeta.ruta + L"\\bytecode.cvd", a_texto(ultimo_tocado));
  CHECK_FALSE(verificar_cvd_de_archivo(carpeta.ruta + L"\\bytecode.cvd", cual));
  escribir_bytes(carpeta.ruta + L"\\bueno.cvd", a_texto(original));
  CHECK(verificar_cvd_de_archivo(carpeta.ruta + L"\\bueno.cvd", cual));

  auto recortado = original;
  recortado.resize(kBytesCabeceraCvd + 10);
  CHECK_FALSE(verificar_cvd(recortado, cual));
}

TEST_CASE("un cvd oficial con la version, las firmas o la fecha cambiadas en la cabecera no pasa") {
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  struct Caso {
    const wchar_t* archivo;
    protocolo::BaseDeVirus cual;
    const char* info;
  };
  const Caso casos[] = {{L"main.cvd", protocolo::BaseDeVirus::principal, "main.info"},
                        {L"daily.cvd", protocolo::BaseDeVirus::diaria, "daily.info"},
                        {L"bytecode.cvd", protocolo::BaseDeVirus::bytecode, "bytecode.info"}};
  for (const Caso& caso : casos) {
    CAPTURE(caso.info);
    const auto original = leer_bytes(base_oficial() + L"\\" + caso.archivo);
    REQUIRE(verificar_cvd(original, caso.cual));
    const auto info = base_dentro_del_cvd(gsl::span<const std::uint8_t>(original).subspan(kBytesCabeceraCvd));
    REQUIRE(info);
    CHECK(info->nombre == caso.info);
    CHECK(info->primera_linea.rfind("ClamAV-VDB:", 0) == 0);
    const auto cabecera = leer_cabecera_cvd(gsl::span<const std::uint8_t>(original).first(kBytesCabeceraCvd));
    REQUIRE(cabecera);
    CHECK(info->primera_linea.find(":" + std::to_string(cabecera->version) + ":") != std::string::npos);

    const auto inflada = con_campo(original, 2, "999999999");
    const auto leida = leer_cabecera_cvd(gsl::span<const std::uint8_t>(inflada).first(kBytesCabeceraCvd));
    REQUIRE(leida);
    CHECK(leida->version == 999999999u);
    CHECK_FALSE(verificar_cvd(inflada, caso.cual));
    CHECK_FALSE(verificar_cvd(con_campo(original, 3, std::to_string(cabecera->firmas + 1)), caso.cual));
    CHECK_FALSE(verificar_cvd(con_campo(original, 4, std::to_string(cabecera->nivel + 1)), caso.cual));
    CHECK_FALSE(verificar_cvd(con_campo(original, 8, std::to_string(cabecera->fecha_s + 86400)), caso.cual));
    CHECK(verificar_cvd(con_campo(original, 2, std::to_string(cabecera->version)), caso.cual));
  }
}

TEST_CASE("instalar_base no acepta la diaria con la version inflada y reemplaza una instalada asi") {
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  const auto diaria = leer_bytes(base_oficial() + L"\\daily.cvd");
  REQUIRE(diaria.size() > kBytesCabeceraCvd);
  const auto cabecera = leer_cabecera_cvd(gsl::span<const std::uint8_t>(diaria).first(kBytesCabeceraCvd));
  REQUIRE(cabecera);
  const std::uint64_t ahora_ms = (cabecera->fecha_s + 3600) * 1000;
  const auto inflada = con_campo(diaria, 2, "999999999");
  CarpetaTemporal carpeta(L"inflada");
  const std::wstring ruta = carpeta.ruta + L"\\daily.cvd";
  CHECK_FALSE(instalar_base(carpeta.ruta, protocolo::BaseDeVirus::diaria, inflada, ahora_ms));
  escribir_bytes(ruta, a_texto(inflada));
  CHECK_FALSE(verificar_cvd_de_archivo(ruta, protocolo::BaseDeVirus::diaria));
  CHECK(instalar_base(carpeta.ruta, protocolo::BaseDeVirus::diaria, diaria, ahora_ms));
  const auto instalada = verificar_cvd_de_archivo(ruta, protocolo::BaseDeVirus::diaria);
  REQUIRE(instalada);
  CHECK(instalada->version == cabecera->version);
}

TEST_CASE("se_puede_instalar acepta fechas futuras (reloj atrasado) y rechaza la diaria vencida y volver atras") {
  constexpr std::uint64_t ahora = 1767225600;
  constexpr std::uint64_t dia = 86400;
  const auto cabecera = [](std::uint32_t version, std::uint64_t fecha_s) {
    CabeceraCvd c{};
    c.version = version;
    c.fecha_s = fecha_s;
    return c;
  };
  const auto principal = protocolo::BaseDeVirus::principal;
  const auto diaria = protocolo::BaseDeVirus::diaria;
  const auto bytecode = protocolo::BaseDeVirus::bytecode;
  CHECK(se_puede_instalar(cabecera(10, ahora), std::nullopt, principal, ahora));

  CHECK(se_puede_instalar(cabecera(10, ahora + dia), std::nullopt, diaria, ahora));
  CHECK(se_puede_instalar(cabecera(10, ahora + dia + 1), std::nullopt, diaria, ahora));
  CHECK(se_puede_instalar(cabecera(10, ahora + 30 * dia), std::nullopt, bytecode, ahora));
  constexpr std::uint64_t pila_gastada = 1230768000;
  CHECK(se_puede_instalar(cabecera(10, ahora), std::nullopt, diaria, pila_gastada));
  CHECK(se_puede_instalar(cabecera(11, ahora), cabecera(10, ahora - dia), diaria, pila_gastada));

  CHECK_FALSE(se_puede_instalar(cabecera(10, ahora - 30 * dia), std::nullopt, diaria, ahora));
  CHECK(se_puede_instalar(cabecera(10, ahora - 29 * dia), std::nullopt, diaria, ahora));
  CHECK(se_puede_instalar(cabecera(10, ahora - 300 * dia), std::nullopt, principal, ahora));
  CHECK(se_puede_instalar(cabecera(10, ahora - 300 * dia), std::nullopt, bytecode, ahora));

  const std::optional<CabeceraCvd> instalada = cabecera(20, ahora - dia);
  CHECK_FALSE(se_puede_instalar(cabecera(19, ahora), instalada, diaria, ahora));
  CHECK(se_puede_instalar(cabecera(20, ahora), instalada, diaria, ahora));
  CHECK(se_puede_instalar(cabecera(21, ahora), instalada, diaria, ahora));

  const std::optional<CabeceraCvd> futura = cabecera(999999, ahora + 10 * dia);
  CHECK_FALSE(se_puede_instalar(cabecera(5, ahora), futura, principal, ahora));
  CHECK(se_puede_instalar(cabecera(5, ahora), std::nullopt, principal, ahora));

  CHECK(se_puede_instalar(cabecera(1, 1), std::nullopt, diaria, 0));
  CHECK(se_puede_instalar(cabecera(1, ~0ull), std::nullopt, principal, ahora));
}

TEST_CASE("instalar_base acepta solo la base oficial y reemplaza una instalada que no sirve") {
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  const auto oficial = leer_bytes(base_oficial() + L"\\bytecode.cvd");
  const auto diaria = leer_bytes(base_oficial() + L"\\daily.cvd");
  REQUIRE(oficial.size() > kBytesCabeceraCvd);
  REQUIRE(diaria.size() > kBytesCabeceraCvd);
  const auto cabecera = leer_cabecera_cvd(gsl::span<const std::uint8_t>(oficial).first(kBytesCabeceraCvd));
  REQUIRE(cabecera);
  const std::uint64_t ahora_ms = (cabecera->fecha_s + 3600) * 1000;
  const auto bytecode = protocolo::BaseDeVirus::bytecode;
  CarpetaTemporal carpeta(L"instalar");
  const std::wstring ruta = carpeta.ruta + L"\\bytecode.cvd";
  escribir_bytes(ruta, cabecera_cvd(999999, cabecera->fecha_s));
  const auto falsa = leer_cabecera_de_archivo(ruta);
  REQUIRE(falsa);
  CHECK(falsa->version == 999999u);

  CHECK(instalar_base(carpeta.ruta, bytecode, oficial, ahora_ms));
  const auto instalada = verificar_cvd_de_archivo(ruta, bytecode);
  REQUIRE(instalada);
  CHECK(instalada->version == cabecera->version);
  CHECK(instalar_base(carpeta.ruta, bytecode, oficial, ahora_ms));

  auto tocada = oficial;
  tocada.back() ^= 0x01;
  CHECK_FALSE(instalar_base(carpeta.ruta, bytecode, tocada, ahora_ms));
  CHECK(verificar_cvd_de_archivo(ruta, bytecode));
  CHECK_FALSE(instalar_base(carpeta.ruta, bytecode, diaria, ahora_ms));

  CarpetaTemporal otra(L"instalar_futuro");
  CHECK(instalar_base(otra.ruta, bytecode, oficial, (cabecera->fecha_s - 2 * 86400) * 1000));
  CHECK(existe(otra.ruta + L"\\bytecode.cvd"));

  CarpetaTemporal vacia(L"instalar_falso");
  CHECK_FALSE(instalar_base(vacia.ruta, bytecode, a_bytes(cabecera_cvd(5, cabecera->fecha_s)), ahora_ms));
  CHECK_FALSE(existe(vacia.ruta + L"\\bytecode.cvd"));
}

TEST_CASE("con el reloj atrasado una base de fecha futura se usa con su fecha") {
  Falso f;
  REQUIRE(f.listo);
  const std::uint64_t fecha_s = kAhoraMs / 1000ull + 3000ull * 86400ull;
  escribir_base(f.base.ruta, fecha_s);
  Trabados trabados;
  std::uint64_t fecha = 123;
  CHECK(trabar_base(f.base.ruta, kAhoraMs, trabados, fecha) == Problema::ninguno);
  CHECK(fecha == fecha_s * 1000ull);
  trabados.clear();
  auto clam = clamav(f.opciones(), f.entorno());
  CHECK(clam->estado() == protocolo::EstadoAntivirus::listo);
  CHECK(clam->fecha_de_la_base_ms() == fecha_s * 1000ull);
  f.modo("limpio");
  std::vector<Resultado> r;
  CHECK(clam->analizar(tres_archivos(f), r) == Problema::ninguno);
  REQUIRE(r.size() == 3);
  CHECK(r[0].conclusion == Conclusion::limpio);
}

TEST_CASE("trabar_base sin carpeta o con un cvd que falta no sirve") {
  Trabados t;
  std::uint64_t fecha = 0;
  CHECK(trabar_base(L"", kAhoraMs, t, fecha) == Problema::sin_base);
  CarpetaTemporal vacia(L"sin_cvd");
  CHECK(trabar_base(vacia.ruta, kAhoraMs, t, fecha) == Problema::sin_base);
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
  const std::wstring control = o.carpeta_trabajo + L"\\fresh\\datos\\ventrik_falso.txt";
  crear_carpetas(o.carpeta_trabajo + L"\\fresh\\datos");
  escribir_texto(control, "fresh_ok");
  CHECK(actualizar_base(o) == Actualizacion::al_dia);
  CHECK_FALSE(existe(base.ruta + L"\\main.cvd"));
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea la parte que instala");
    return;
  }
  CarpetaTemporal origen(L"fresh_origen");
  REQUIRE(leible_para_contenedores(origen.ruta));
  REQUIRE(copiar(base_oficial() + L"\\bytecode.cvd", origen.ruta + L"\\bytecode.cvd"));
  std::string origen_ascii;
  for (const wchar_t c : origen.ruta) {
    origen_ascii.push_back(static_cast<char>(c));
  }
  escribir_texto(control, "fresh_ok\n" + origen_ascii);
  CHECK(actualizar_base(o) == Actualizacion::actualizada);
  CHECK(verificar_cvd_de_archivo(base.ruta + L"\\bytecode.cvd", protocolo::BaseDeVirus::bytecode).has_value());
  CHECK_FALSE(existe(base.ruta + L"\\main.cvd"));
}

TEST_CASE("actualizar_base cuenta como falla que freshclam termine con error aunque queden .cvd de antes") {
  Falso f;
  REQUIRE(f.listo);
  Opciones o = f.opciones();
  const std::wstring control = o.carpeta_trabajo + L"\\fresh\\datos\\ventrik_falso.txt";
  crear_carpetas(o.carpeta_trabajo + L"\\fresh\\datos");
  escribir_texto(control, "fresh_ok");
  CHECK(actualizar_base(o) == Actualizacion::al_dia);
  escribir_texto(control, "fresh_falla");
  InformeDeActualizacion informe;
  CHECK(actualizar_base(o, &informe) == Actualizacion::fallo);
  CHECK(informe.error == "no se pudo bajar la base");
  CHECK(informe.versiones.empty());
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
  if (!hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  const auto oficial = leer_bytes(base_oficial() + L"\\bytecode.cvd");
  REQUIRE(oficial.size() > kBytesCabeceraCvd);
  const auto cabecera_oficial = leer_cabecera_cvd(gsl::span<const std::uint8_t>(oficial).first(kBytesCabeceraCvd));
  REQUIRE(cabecera_oficial);
  CarpetaTemporal base(L"reemplazo");
  escribir_base(base.ruta, kAhoraMs / 1000ull, 100);
  const std::wstring ruta = base.ruta + L"\\bytecode.cvd";
  const HANDLE manija = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(manija != INVALID_HANDLE_VALUE);
  CHECK(instalar_base(base.ruta, protocolo::BaseDeVirus::bytecode, oficial,
                      (cabecera_oficial->fecha_s + 3600) * 1000));
  std::vector<std::uint8_t> vieja(kBytesCabeceraCvd);
  DWORD leidos = 0;
  REQUIRE(ReadFile(manija, vieja.data(), static_cast<DWORD>(vieja.size()), &leidos, nullptr) != 0);
  REQUIRE(leidos == static_cast<DWORD>(vieja.size()));
  const auto cabecera_vieja = leer_cabecera_cvd(gsl::span<const std::uint8_t>(vieja.data(), vieja.size()));
  REQUIRE(cabecera_vieja);
  CHECK(cabecera_vieja->version == 100u);
  CloseHandle(manija);
  const auto instalada = verificar_cvd_de_archivo(ruta, protocolo::BaseDeVirus::bytecode);
  REQUIRE(instalada);
  CHECK(instalada->version == cabecera_oficial->version);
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
  InformeDeActualizacion informe;
  CHECK(actualizar_base(o, &informe) != Actualizacion::fallo);
  CHECK(informe.vieja);
}

TEST_CASE("la caja solo escribe en su carpeta aunque otra tenga integridad baja (lo que frena en XP es el token)") {
  CarpetaTemporal programa(L"caja_prog");
  CarpetaTemporal permitida(L"caja_si");
  CarpetaTemporal otra(L"caja_no");
  REQUIRE(copiar(carpeta_del_exe() + L"\\clamav_falso.exe", programa.ruta + L"\\escritor.exe"));
  REQUIRE(aplicar_sddl(otra.ruta, L"D:P(A;OICI;FA;;;AU)(A;OICI;FA;;;SY)",
                       DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION) == ERROR_SUCCESS);
  const DWORD etiqueta = aplicar_sddl(otra.ruta, L"S:(ML;OICI;NW;;;LW)", LABEL_SECURITY_INFORMATION);
  CHECK((etiqueta == ERROR_SUCCESS || etiqueta == ERROR_INVALID_DATA));
  PedidoDeCaja pedido;
  pedido.programa = programa.ruta + L"\\escritor.exe";
  pedido.argumentos = {permitida.ruta + L"\\dentro.txt", otra.ruta + L"\\afuera.txt", programa.ruta + L"\\al_lado.txt"};
  pedido.carpeta_de_trabajo = programa.ruta;
  pedido.carpeta_escribible = permitida.ruta;
  pedido.tiempo_maximo = std::chrono::milliseconds(30000);
  const ResultadoDeCaja r = correr_en_caja(pedido);
  CAPTURE(r.salida);
  REQUIRE(r.fin == FinDeCaja::termino);
  CHECK(r.codigo == 0u);
  CHECK(existe(permitida.ruta + L"\\dentro.txt"));
  CHECK_FALSE(existe(otra.ruta + L"\\afuera.txt"));
  CHECK_FALSE(existe(programa.ruta + L"\\al_lado.txt"));
  CHECK(r.salida.find("negado") != std::string::npos);
}

TEST_CASE("ClamAV en la caja no escribe en su carpeta de trabajo y su temporal queda vacio") {
  Falso f;
  REQUIRE(f.listo);
  const auto tanda = tres_archivos(f);
  const std::wstring tmp = f.trabajo.ruta + L"\\tmp";
  crear_carpetas(tmp + L"\\vieja");
  escribir_bytes(tmp + L"\\vieja\\resto.txt", "x");
  escribir_bytes(tmp + L"\\suelto.txt", "y");
  for (const char* modo : {"escribe_afuera", "deja_basura"}) {
    CAPTURE(modo);
    f.modo(modo);
    std::vector<Resultado> r;
    CHECK(clamav(f.opciones(), f.entorno())->analizar(tanda, r) == Problema::ninguno);
    REQUIRE(r.size() == 3);
    for (const Resultado& resultado : r) {
      CHECK(resultado.conclusion == Conclusion::limpio);
    }
    CHECK_FALSE(existe(f.trabajo.ruta + L"\\intruso.txt"));
    CHECK_FALSE(existe(f.trabajo.ruta + L"\\lista.txt"));
    CHECK(carpeta_vacia(tmp));
  }
}

TEST_CASE("si el temporal de ClamAV no se puede vaciar no se analiza") {
  Falso f;
  REQUIRE(f.listo);
  f.modo("limpio");
  const auto tanda = tres_archivos(f);
  const std::wstring tmp = f.trabajo.ruta + L"\\tmp";
  crear_carpetas(tmp);
  Manija trabado(CreateFileW((tmp + L"\\trabado.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr));
  REQUIRE(trabado.get() != INVALID_HANDLE_VALUE);
  std::vector<Resultado> r;
  clamav(f.opciones(), f.entorno())->analizar(tanda, r);
  REQUIRE(r.size() == 3);
  for (const Resultado& resultado : r) {
    CHECK(resultado.conclusion == Conclusion::no_se_pudo);
  }
  trabado.reset();
  std::vector<Resultado> r2;
  CHECK(clamav(f.opciones(), f.entorno())->analizar(tanda, r2) == Problema::ninguno);
  REQUIRE(r2.size() == 3);
  for (const Resultado& resultado : r2) {
    CHECK(resultado.conclusion == Conclusion::limpio);
  }
}

TEST_CASE("argumentos_de_clamscan carga solo los tres cvd oficiales y con topes de 2 GB") {
  const auto a = argumentos_de_clamscan(L"C:\\base", L"C:\\t\\tmp", L"C:\\t\\lista.txt", std::chrono::milliseconds(5000),
                                        true);
  const auto tiene = [&a](const std::wstring& s) { return std::find(a.begin(), a.end(), s) != a.end(); };
  REQUIRE(a.size() >= 4);
  CHECK(a[0] == L"--database=C:\\base\\daily.cvd");
  CHECK(a[1] == L"--database=C:\\base\\main.cvd");
  CHECK(a[2] == L"--database=C:\\base\\bytecode.cvd");
  CHECK(tiene(L"--official-db-only=yes"));
  CHECK_FALSE(tiene(L"--database=C:\\base"));
  CHECK(tiene(L"--max-filesize=2048M"));
  CHECK(tiene(L"--max-scansize=2048M"));
  CHECK(tiene(L"--tempdir=C:\\t\\tmp"));
  CHECK(tiene(L"--file-list=C:\\t\\lista.txt"));
  CHECK(tiene(L"--max-scantime=5000"));
  CHECK(std::none_of(a.begin(), a.end(),
                     [](const std::wstring& s) { return s.rfind(L"--fail-if-cvd-older-than", 0) == 0; }));
  const auto prueba = argumentos_de_clamscan(L"C:\\base", L"C:\\t\\tmp", L"C:\\t\\lista.txt",
                                             std::chrono::milliseconds(5000), false);
  REQUIRE(!prueba.empty());
  CHECK(prueba[0] == L"--database=C:\\base");
  CHECK(std::find(prueba.begin(), prueba.end(), L"--official-db-only=no") != prueba.end());
}

TEST_CASE("los lectores de clamscan y freshclam cuentan tambien las lineas vacias para el techo") {
  const std::vector<std::wstring> rutas = {L"C:\\a\\uno"};
  const std::string resumen = "----------- SCAN SUMMARY -----------\nKnown viruses: 3\nEngine version: 1.4.6\n";
  const std::string fin = "C:\\a\\uno: OK\n" + resumen + "Scanned files: 1\n";
  CHECK(leer_salida_de_clamscan(fin, rutas).has_value());
  CHECK_FALSE(leer_salida_de_clamscan(std::string(4 * 1 + 64 + 1, '\n') + fin, rutas).has_value());
  CHECK(leer_salida_de_freshclam("daily.cvd database is up-to-date\n").has_value());
  CHECK_FALSE(leer_salida_de_freshclam(std::string(4000 + 1, '\n')).has_value());
  std::vector<std::wstring> muchas;
  std::string salida;
  for (int i = 0; i < 2000; ++i) {
    muchas.push_back(L"C:\\r\\" + std::to_wstring(i));
    salida += "C:\\r\\" + std::to_string(i) + ": OK\n";
  }
  salida += resumen + "Scanned files: 2000\n";
  const auto leida = leer_salida_de_clamscan(salida, muchas);
  REQUIRE(leida);
  REQUIRE(leida->resultados.size() == 2000);
  CHECK(std::all_of(leida->resultados.begin(), leida->resultados.end(),
                    [](const Resultado& r) { return r.conclusion == Conclusion::limpio; }));
  muchas.push_back(muchas.front());
  CHECK_FALSE(leer_salida_de_clamscan(salida, muchas).has_value());
}

TEST_CASE("con_lo_de_fabrica sube lo que las pruebas bajan") {
  CHECK(es_el_programa_de_pruebas());
  Opciones o;
  o.solo_base_oficial = false;
  o.minimo_firmas = 0;
  o.motor_esperado = "9.9.9-falso";
  const Opciones fabrica = con_lo_de_fabrica(o);
  CHECK(fabrica.solo_base_oficial);
  CHECK(fabrica.minimo_firmas == kMinimoDeFirmas);
  CHECK(fabrica.motor_esperado.empty());
  Opciones mas;
  mas.minimo_firmas = kMinimoDeFirmas + 5;
  CHECK(con_lo_de_fabrica(mas).minimo_firmas == kMinimoDeFirmas + 5);
}

TEST_CASE("trabar_programas no deja cambiar ni borrar los programas mientras estan trabados") {
  Falso f;
  REQUIRE(f.listo);
  const Opciones o = f.opciones();
  const std::wstring clamscan = f.programas.ruta + L"\\clamscan.exe";
  const auto abrir_para_escribir = [&clamscan]() {
    return Manija(CreateFileW(clamscan.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  };
  {
    Trabados t;
    REQUIRE(trabar_programas(o.clamav, t) == Problema::ninguno);
    CHECK(t.size() == 2);
    CHECK(abrir_para_escribir().get() == INVALID_HANDLE_VALUE);
    CHECK(DeleteFileW(clamscan.c_str()) == 0);
    CHECK(MoveFileW(clamscan.c_str(), (f.programas.ruta + L"\\otro.exe").c_str()) == 0);
  }
  CHECK(abrir_para_escribir().get() != INVALID_HANDLE_VALUE);
  escribir_bytes(f.programas.ruta + L"\\version.dll", "x");
  Trabados t2;
  CHECK(trabar_programas(o.clamav, t2) == Problema::sobra_archivo);
}

TEST_CASE("el analisis se corta si el disco se queda sin lugar") {
  Falso f;
  REQUIRE(f.listo);
  f.modo("tarda");
  const auto tanda = tres_archivos(f);
  Opciones o = f.opciones();
  o.tiempo_de_carga = std::chrono::milliseconds(30000);
  Entorno e = f.entorno();
  const auto llamadas = std::make_shared<int>(0);
  e.espacio_libre = [llamadas](const std::wstring&) -> std::uint64_t {
    const int vez = (*llamadas)++;
    return vez < 40 ? (8ull * 1024 * 1024 * 1024) >> vez : 0ull;
  };
  const DWORD inicio = GetTickCount();
  std::vector<Resultado> r;
  clamav(o, e)->analizar(tanda, r);
  const DWORD tardo = GetTickCount() - inicio;
  REQUIRE(r.size() == 3);
  for (const Resultado& resultado : r) {
    CHECK(resultado.conclusion == Conclusion::no_se_pudo);
  }
  CHECK(tardo < 20000u);
  CHECK(*llamadas > 1);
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

TEST_CASE("la caja elige la bandera de solo escritura segun Windows y comprueba que restringe solo eso") {
  CHECK(bandera_de_solo_escritura(5) == 0x4ul);
  CHECK(bandera_de_solo_escritura(6) == 0x8ul);
  CHECK(bandera_de_solo_escritura(10) == 0x8ul);
  HANDLE propio = nullptr;
  REQUIRE(OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_QUERY, &propio) != 0);
  const Manija token_propio(propio);
  std::vector<BYTE> nulo(SECURITY_MAX_SID_SIZE);
  DWORD tam = SECURITY_MAX_SID_SIZE;
  REQUIRE(CreateWellKnownSid(WinNullSid, nullptr, nulo.data(), &tam) != 0);
  SID_AND_ATTRIBUTES restrictivo = {reinterpret_cast<PSID>(nulo.data()), 0};
  const auto restringido = [&](DWORD bandera) {
    HANDLE nuevo = nullptr;
    CreateRestrictedToken(propio, bandera, 0, nullptr, 0, nullptr, 1, &restrictivo, &nuevo);
    return Manija(nuevo);
  };
  const Manija solo_escritura = restringido(bandera_de_solo_escritura(es_windows_xp() ? 5 : 10));
  const Manija todo = restringido(0);
  REQUIRE(solo_escritura);
  REQUIRE(todo);
  CHECK(restringe_solo_la_escritura(solo_escritura.get()));
  CHECK_FALSE(restringe_solo_la_escritura(todo.get()));
}

TEST_CASE("la caja corre en un escritorio propio: no abre el del usuario ni le mueve el raton") {
  CarpetaTemporal programa(L"escritorio_prog");
  CarpetaTemporal permitida(L"escritorio_si");
  REQUIRE(copiar(carpeta_del_exe() + L"\\clamav_falso.exe", programa.ruta + L"\\escritorio.exe"));
  PedidoDeCaja p;
  p.programa = programa.ruta + L"\\escritorio.exe";
  p.carpeta_de_trabajo = programa.ruta;
  p.carpeta_escribible = permitida.ruta;
  const HWINSTA estacion = GetProcessWindowStation();
  const ResultadoDeCaja r = correr_en_caja(p);
  CAPTURE(r.salida);
  CHECK(r.fin == FinDeCaja::termino);
  CHECK(GetProcessWindowStation() == estacion);
  CHECK(r.salida.find("en VentrikCaja") != std::string::npos);
  CHECK(r.salida.find("\nestacion ") != std::string::npos);
  CHECK(r.salida.find("\nestacion WinSta0") == std::string::npos);
  CHECK(r.salida.find("\ndefault negado") != std::string::npos);
  CHECK(r.salida.find("leer default negado") != std::string::npos);
  CHECK(r.salida.find("propio negado") != std::string::npos);
  CHECK(r.salida.find("entrada negado") != std::string::npos);
  CHECK(r.salida.find("teclear 0") != std::string::npos);
  CHECK((r.salida.find("captura negada") != std::string::npos || r.salida.find("captura 0\n") != std::string::npos));
}

TEST_CASE("freshclam y 7-Zip reales arrancan en la caja sin el SID de la sesion" * doctest::timeout(120)) {
  const std::wstring freshclam = carpeta_clamav_real() + L"\\freshclam.exe";
  const std::wstring siete = carpeta_del_exe() + L"\\7zip\\7z.exe";
  if (!existe(freshclam) || !existe(siete)) {
    MESSAGE("Sin freshclam ni 7-Zip reales: se saltea");
    return;
  }
  CarpetaTemporal trabajo(L"reales_caja");
  const std::wstring datos = trabajo.ruta + L"\\datos";
  crear_carpetas(datos);
  std::string datos_ascii;
  for (const wchar_t c : datos) {
    datos_ascii.push_back(static_cast<char>(c));
  }
  const std::wstring conf = trabajo.ruta + L"\\freshclam.conf";
  escribir_texto(conf, "DatabaseDirectory " + datos_ascii +
                           "\nDatabaseMirror 127.0.0.1\nDNSDatabaseInfo no\nScriptedUpdates no\nTestDatabases no\n"
                           "ConnectTimeout 5\nReceiveTimeout 5\nMaxAttempts 1\n");
  PedidoDeCaja fresh;
  fresh.programa = freshclam;
  fresh.argumentos = {L"--config-file=" + conf, L"--datadir=" + datos, L"--stdout"};
  fresh.carpeta_de_trabajo = trabajo.ruta;
  fresh.carpeta_escribible = datos;
  fresh.techo_de_memoria = 1024ull * 1024 * 1024;
  if (es_windows_xp()) {
    MESSAGE("En XP no se usa freshclam (la base la manda el servidor): se saltea esa parte");
  } else {
    const ResultadoDeCaja rf = correr_en_caja(fresh);
    CAPTURE(rf.salida);
    CHECK(rf.fin == FinDeCaja::termino);
    CHECK(rf.salida.find("127.0.0.1") != std::string::npos);
  }
  PedidoDeCaja zip;
  zip.programa = siete;
  zip.argumentos = {L"i"};
  zip.carpeta_de_trabajo = trabajo.ruta;
  zip.carpeta_escribible = datos;
  const ResultadoDeCaja rz = correr_en_caja(zip);
  CHECK(rz.fin == FinDeCaja::termino);
  CHECK(rz.codigo == 0u);
  CHECK(rz.salida.find("7-Zip") != std::string::npos);
}

TEST_CASE("la caja con internet abre las raices de certificados como freshclam y sigue escribiendo solo en su carpeta") {
  CarpetaTemporal programa(L"cert_prog");
  CarpetaTemporal permitida(L"cert_si");
  CarpetaTemporal otra(L"cert_no");
  REQUIRE(copiar(carpeta_del_exe() + L"\\clamav_falso.exe", programa.ruta + L"\\certificados.exe"));
  REQUIRE(copiar(carpeta_del_exe() + L"\\clamav_falso.exe", programa.ruta + L"\\escritor.exe"));
  const HMODULE userenv = LoadLibraryW(L"userenv.dll");
  const bool hay_contenedor = userenv != nullptr && GetProcAddress(userenv, "CreateAppContainerProfile") != nullptr;
  for (const bool con_internet : {false, true}) {
    CAPTURE(con_internet);
    PedidoDeCaja p;
    p.programa = programa.ruta + L"\\certificados.exe";
    p.carpeta_de_trabajo = programa.ruta;
    p.carpeta_escribible = permitida.ruta;
    p.con_internet = con_internet;
    const ResultadoDeCaja r = correr_en_caja(p);
    CAPTURE(r.salida);
    CHECK(r.fin == FinDeCaja::termino);
    if (!es_windows_xp()) {
      CHECK(r.salida.find("raices leer si") != std::string::npos);
      CHECK(r.salida.find(con_internet && hay_contenedor ? "raices como freshclam si" : "raices como freshclam no 5") !=
            std::string::npos);
    }
    const std::wstring sufijo = con_internet ? L"_con.txt" : L"_sin.txt";
    p.programa = programa.ruta + L"\\escritor.exe";
    p.argumentos = {permitida.ruta + L"\\dentro" + sufijo, otra.ruta + L"\\afuera" + sufijo,
                    programa.ruta + L"\\al_lado" + sufijo};
    const ResultadoDeCaja e = correr_en_caja(p);
    CAPTURE(e.salida);
    CHECK(e.fin == FinDeCaja::termino);
    CHECK(existe(permitida.ruta + L"\\dentro" + sufijo));
    CHECK_FALSE(existe(otra.ruta + L"\\afuera" + sufijo));
    CHECK_FALSE(existe(programa.ruta + L"\\al_lado" + sufijo));
  }
}

TEST_CASE("freshclam real baja la base dentro de la caja (solo con VENTRIK_FRESHCLAM_REAL)" * doctest::timeout(900)) {
  std::array<wchar_t, MAX_PATH> semilla{};
  const DWORD largo = GetEnvironmentVariableW(L"VENTRIK_FRESHCLAM_REAL", semilla.data(), MAX_PATH);
  if (largo == 0 || largo >= MAX_PATH || !existe(carpeta_clamav_real() + L"\\freshclam.exe")) {
    MESSAGE("Sin VENTRIK_FRESHCLAM_REAL o sin freshclam real: se saltea");
    return;
  }
  CarpetaTemporal base(L"fresh_real_base");
  CarpetaTemporal trabajo(L"fresh_real");
  const std::wstring datos = trabajo.ruta + L"\\fresh\\datos";
  crear_carpetas(datos);
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    copiar(std::wstring(semilla.data(), largo) + L"\\" + nombre, datos + L"\\" + nombre);
  }
  Opciones o;
  o.clamav = Programas{carpeta_clamav_real(), huellas_de_clamav()};
  o.carpeta_base = base.ruta;
  o.carpeta_trabajo = trabajo.ruta;
  InformeDeActualizacion informe;
  const Actualizacion a = actualizar_base(o, &informe);
  MESSAGE(informe.salida);
  CAPTURE(informe.error);
  CAPTURE(informe.versiones);
  CHECK((a == Actualizacion::actualizada || a == Actualizacion::al_dia));
  CHECK(informe.versiones.find("bytecode.cvd ") != std::string::npos);
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    CHECK(existe(base.ruta + L"\\" + nombre));
  }
}

TEST_CASE("el temporal de ClamAV se vacia aunque la caja deje solo lectura, permisos cerrados, enlaces y un arbol sin fondo, y nunca se traba") {
  Falso f;
  REQUIRE(f.listo);
  const auto tanda = tres_archivos(f);
  const std::wstring tmp = f.trabajo.ruta + L"\\tmp";
  const std::wstring largo = L"\\\\?\\" + tmp;
  const auto archivo = [](const std::wstring& ruta) {
    const Manija h(CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    return h.get() != INVALID_HANDLE_VALUE;
  };
  const auto enlace = [](const std::wstring& ruta, const std::wstring& original) {
    return CreateHardLinkW(ruta.c_str(), original.c_str(), nullptr) != 0;
  };
  const auto solo_lectura = [](const std::wstring& ruta) {
    const DWORD atributos = GetFileAttributesW(ruta.c_str());
    return atributos != INVALID_FILE_ATTRIBUTES && (atributos & FILE_ATTRIBUTE_READONLY) != 0;
  };
  const auto analizar_tanda = [&]() {
    std::vector<Resultado> r;
    clamav(f.opciones(), f.entorno())->analizar(tanda, r);
    return r.size() == 3 ? r[0].conclusion : Conclusion::no_se_pudo;
  };
  const std::wstring lista = f.trabajo.ruta + L"\\lista_vacia.txt";
  escribir_texto(lista, "");
  PedidoDeCaja sucio;
  sucio.programa = f.programas.ruta + L"\\clamscan.exe";
  sucio.argumentos = {L"--file-list=" + lista};
  sucio.carpeta_de_trabajo = f.trabajo.ruta;
  sucio.carpeta_escribible = tmp;
  WIN32_FIND_DATAW dato{};
  for (int vuelta = 0; vuelta < 9; ++vuelta) {
    CAPTURE(vuelta);
    f.modo("ensucia");
    REQUIRE(crear_carpetas(tmp));
    const ResultadoDeCaja r = correr_en_caja(sucio);
    CAPTURE(r.salida);
    REQUIRE(r.salida.find("ensucia 10") != std::string::npos);
    REQUIRE(solo_lectura(tmp + L"\\enlace.txt"));
    REQUIRE(solo_lectura(tmp + L"\\protegido.txt"));
    REQUIRE_FALSE(SetFileAttributesW((tmp + L"\\protegido.txt").c_str(), FILE_ATTRIBUTE_NORMAL));
    REQUIRE(FindFirstFileW((tmp + L"\\cerrada\\*").c_str(), &dato) == INVALID_HANDLE_VALUE);
    REQUIRE_FALSE(existe(tmp + L"\\b"));
    f.modo("limpio");
    CHECK(analizar_tanda() == Conclusion::limpio);
    CHECK(carpeta_vacia(tmp));
    CHECK_FALSE(existe(tmp + L"-1"));
  }
  REQUIRE(archivo(largo + L"\\con"));
  REQUIRE(archivo(largo + L"\\punto."));
  REQUIRE(CreateDirectoryW((largo + L"\\carpeta.").c_str(), nullptr) != 0);
  REQUIRE(archivo(largo + L"\\carpeta.\\aux.txt"));
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK(carpeta_vacia(tmp));
  CHECK_FALSE(existe(tmp + L"-1"));

  CarpetaTemporal afuera(L"tmp_afuera");
  const std::wstring original = afuera.ruta + L"\\del_usuario.txt";
  REQUIRE(archivo(original));
  REQUIRE(SetFileAttributesW(original.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
  REQUIRE(enlace(tmp + L"\\enlace.txt", original));
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK(carpeta_vacia(tmp));
  CHECK(existe(tmp + L"-1\\enlace.txt"));
  CHECK(solo_lectura(original));
  CHECK(analizar_tanda() == Conclusion::limpio);

  const std::wstring antes = seguridad_de(original);
  REQUIRE(antes != L"?");
  for (int i = 2; i <= 8; ++i) {
    const std::wstring viejo = tmp + L"-" + std::to_wstring(i);
    REQUIRE(CreateDirectoryW(viejo.c_str(), nullptr) != 0);
    REQUIRE(enlace(viejo + L"\\enlace.txt", original));
  }
  for (int vuelta = 0; vuelta < 2; ++vuelta) {
    REQUIRE(enlace(tmp + L"\\enlace.txt", original));
    CHECK(analizar_tanda() == Conclusion::limpio);
    CHECK(carpeta_vacia(tmp));
  }
  CHECK_FALSE(existe(tmp + L"-9"));
  CHECK_FALSE(carpeta_vacia(tmp + L"-8"));
  for (int i = 3; i < 16; ++i) {
    REQUIRE(enlace(tmp + L"-8\\relleno" + std::to_wstring(i) + L".txt", original));
  }
  REQUIRE(enlace(tmp + L"\\enlace.txt", original));
  CHECK(analizar_tanda() == Conclusion::no_se_pudo);
  CHECK(existe(tmp + L"\\enlace.txt"));
  const std::wstring relleno = tmp + L"-8\\relleno15.txt";
  REQUIRE(SetFileAttributesW(relleno.c_str(), FILE_ATTRIBUTE_NORMAL) != 0);
  REQUIRE(DeleteFileW(relleno.c_str()) != 0);
  REQUIRE(SetFileAttributesW(original.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK(carpeta_vacia(tmp));
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK(solo_lectura(original));
  CHECK(seguridad_de(original) == antes);
}

TEST_CASE("una carpeta de trabajo con punto, dos puntos o barra comun analiza y vacia su temporal") {
  Falso f;
  REQUIRE(f.listo);
  f.modo("deja_basura");
  const auto tanda = tres_archivos(f);
  const std::size_t barra = f.trabajo.ruta.find_last_of(L'\\');
  const std::wstring nombre = f.trabajo.ruta.substr(barra + 1);
  int caso = 0;
  for (const std::wstring& trabajo : {f.trabajo.ruta + L"\\.", f.trabajo.ruta + L"\\..\\" + nombre,
                                      f.trabajo.ruta.substr(0, barra) + L"/" + nombre}) {
    CAPTURE(++caso);
    Opciones o = f.opciones();
    o.carpeta_trabajo = trabajo;
    std::vector<Resultado> r;
    CHECK(clamav(o, f.entorno())->analizar(tanda, r) == Problema::ninguno);
    REQUIRE(r.size() == 3);
    CHECK(r[0].conclusion == Conclusion::limpio);
    CHECK(carpeta_vacia(f.trabajo.ruta + L"\\tmp"));
    CHECK_FALSE(existe(f.trabajo.ruta + L"\\tmp-1"));
  }
}

TEST_CASE("una junta en lugar del temporal o adentro no hace tocar nada de afuera") {
  Falso f;
  REQUIRE(f.listo);
  f.modo("limpio");
  const auto tanda = tres_archivos(f);
  const auto analizar_tanda = [&]() {
    std::vector<Resultado> r;
    clamav(f.opciones(), f.entorno())->analizar(tanda, r);
    return r.size() == 3 ? r[0].conclusion : Conclusion::no_se_pudo;
  };
  CarpetaTemporal afuera(L"junta_afuera");
  const std::wstring del_usuario = afuera.ruta + L"\\del_usuario.txt";
  escribir_texto(del_usuario, "x");
  const std::wstring antes = seguridad_de(afuera.ruta);
  REQUIRE(antes != L"?");
  const std::wstring tmp = f.trabajo.ruta + L"\\tmp";
  REQUIRE(hacer_union(tmp, afuera.ruta));
  PedidoDeCaja p;
  p.programa = f.programas.ruta + L"\\clamscan.exe";
  p.carpeta_de_trabajo = f.trabajo.ruta;
  p.carpeta_escribible = tmp;
  CHECK(correr_en_caja(p).fin == FinDeCaja::sin_caja);
  CHECK(seguridad_de(afuera.ruta) == antes);
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK_FALSE(existe(tmp + L"-1"));
  CHECK(existe(del_usuario));
  CHECK(seguridad_de(afuera.ruta) == antes);

  REQUIRE(hacer_union(tmp + L"\\sub", afuera.ruta));
  CHECK_FALSE(como_la_caja([&]() { return DeleteFileW((tmp + L"\\sub\\del_usuario.txt").c_str()) != 0; }));
  CHECK_FALSE(como_la_caja([&]() { return DeleteFileW(del_usuario.c_str()) != 0; }));
  CHECK(como_la_caja([&]() {
    const std::wstring propia = tmp + L"\\propia";
    return CreateDirectoryW(propia.c_str(), nullptr) != 0 && RemoveDirectoryW(propia.c_str()) != 0;
  }));
  CHECK(analizar_tanda() == Conclusion::limpio);
  CHECK(carpeta_vacia(tmp));
  CHECK(existe(del_usuario));
  CHECK(seguridad_de(afuera.ruta) == antes);
}

TEST_CASE("devolver a la caja no atraviesa una junta del medio y si arregla una carpeta de verdad") {
  CarpetaTemporal afuera(L"medio_afuera");
  const std::wstring del_usuario = afuera.ruta + L"\\del_usuario.txt";
  escribir_texto(del_usuario, "x");
  REQUIRE(SetFileAttributesW(del_usuario.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
  const std::wstring antes = seguridad_de(del_usuario);
  REQUIRE(antes != L"?");
  CarpetaTemporal tmp(L"medio_tmp");
  const std::wstring raiz = con_prefijo_largo(tmp.ruta);
  REQUIRE(hacer_union(tmp.ruta + L"\\d", afuera.ruta));
  REQUIRE(crear_carpetas(tmp.ruta + L"\\e\\f"));
  const std::wstring propio = tmp.ruta + L"\\e\\f\\propio.txt";
  escribir_texto(propio, "x");
  REQUIRE_FALSE(como_la_caja([&]() { return DeleteFileW(propio.c_str()) != 0; }));
  devolver_a_la_caja(raiz, raiz + L"\\d\\del_usuario.txt");
  devolver_a_la_caja(raiz, raiz + L"\\e\\f\\propio.txt");
  const std::wstring por_la_junta = tmp.ruta + L"\\d\\del_usuario.txt";
  CHECK_FALSE(como_la_caja([&]() { return SetFileAttributesW(por_la_junta.c_str(), FILE_ATTRIBUTE_NORMAL) != 0; }));
  CHECK_FALSE(como_la_caja([&]() { return DeleteFileW(por_la_junta.c_str()) != 0; }));
  CHECK(seguridad_de(del_usuario) == antes);
  CHECK((GetFileAttributesW(del_usuario.c_str()) & FILE_ATTRIBUTE_READONLY) != 0);
  CHECK(como_la_caja([&]() { return DeleteFileW(propio.c_str()) != 0; }));
  RemoveDirectoryW((tmp.ruta + L"\\d").c_str());
}

TEST_CASE("con --allmatch un archivo con muchas detecciones da virus y no llena el techo") {
  const std::vector<std::wstring> rutas = {L"C:\\a\\uno", L"C:\\a\\dos"};
  std::string salida;
  for (int i = 0; i < 500; ++i) {
    salida += "C:\\a\\uno: Firma.Numero" + std::to_string(i) + " FOUND\n";
  }
  salida += "C:\\a\\dos: OK\n----------- SCAN SUMMARY -----------\nKnown viruses: 3\nEngine version: 1.4.6\n"
            "Scanned files: 2\n";
  const auto leida = leer_salida_de_clamscan(salida, rutas);
  REQUIRE(leida);
  REQUIRE(leida->resultados.size() == 2);
  CHECK(leida->resultados[0].conclusion == Conclusion::virus);
  CHECK(leida->resultados[0].firma == "Firma.Numero0");
  CHECK(leida->resultados[1].conclusion == Conclusion::limpio);
}

TEST_CASE("la espera del candado de la base, el analisis y freshclam se cortan al pedirlo" * doctest::timeout(120)) {
  Falso f;
  REQUIRE(f.listo);
  f.modo("limpio");
  const auto tanda = tres_archivos(f);
  const auto corte_en = [](DWORD ms) {
    const DWORD desde = GetTickCount();
    return std::function<bool()>([desde, ms]() { return GetTickCount() - desde > ms; });
  };
  const auto tardo = [](DWORD desde) { return GetTickCount() - desde; };
  std::atomic<int> paso{0};
  std::thread otro([&paso]() {
    const CandadoDeLaBase tiene(std::chrono::milliseconds(5000));
    paso = tiene.tomado() ? 1 : 2;
    while (paso != 3) {
      Sleep(10);
    }
  });
  while (paso == 0) {
    Sleep(10);
  }
  CHECK(paso == 1);
  DWORD desde = GetTickCount();
  {
    const CandadoDeLaBase espera(std::chrono::minutes(5), corte_en(300));
    CHECK_FALSE(espera.tomado());
  }
  CHECK(tardo(desde) < 3000u);
  Opciones o = f.opciones();
  o.cortar = corte_en(300);
  std::vector<Resultado> r;
  desde = GetTickCount();
  CHECK(clamav(o, f.entorno())->analizar(tanda, r) == Problema::fallo);
  CHECK(actualizar_base(o) == Actualizacion::fallo);
  CHECK(tardo(desde) < 3000u);
  paso = 3;
  otro.join();

  f.modo("tarda");
  o.tiempo_de_carga = std::chrono::milliseconds(30000);
  o.cortar = corte_en(500);
  desde = GetTickCount();
  CHECK(clamav(o, f.entorno())->analizar(tanda, r) == Problema::fallo);
  CHECK(tardo(desde) < 5000u);

  o.espera_por_memoria = std::chrono::minutes(10);
  o.cortar = corte_en(500);
  desde = GetTickCount();
  CHECK(clamav(o, f.entorno(256ull * 1024 * 1024))->analizar(tanda, r) == Problema::fallo);
  CHECK(tardo(desde) < 5000u);

  crear_carpetas(o.carpeta_trabajo + L"\\fresh\\datos");
  escribir_texto(o.carpeta_trabajo + L"\\fresh\\datos\\ventrik_falso.txt", "fresh_tarda");
  o.cortar = corte_en(500);
  desde = GetTickCount();
  CHECK(actualizar_base(o) == Actualizacion::fallo);
  CHECK(tardo(desde) < 5000u);
}

TEST_CASE("quien tiene el candado de crear procesos sube a prioridad normal y despues vuelve a la suya") {
  int durante = 0;
  int despues = 0;
  bool libre_durante = true;
  std::thread([&]() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    {
      const CandadoDeProcesos candado;
      durante = GetThreadPriority(GetCurrentThread());
      std::thread([&libre_durante]() {
        libre_durante = candado_para_crear_procesos().try_lock();
        if (libre_durante) {
          candado_para_crear_procesos().unlock();
        }
      }).join();
    }
    despues = GetThreadPriority(GetCurrentThread());
  }).join();
  CHECK(durante == THREAD_PRIORITY_NORMAL);
  CHECK_FALSE(libre_durante);
  CHECK(despues == THREAD_PRIORITY_LOWEST);
}

}
