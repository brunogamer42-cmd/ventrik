#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <windows.h>
#include <winioctl.h>

#include <mbedtls/sha256.h>
#include <miniz.h>

#include "client/comprimidos.h"
#include "common/antivirus/antivirus.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"
#include "common/cifrado/secreto.h"
#include "common/tipos_de_archivo.h"

#include <doctest/doctest.h>

namespace ventrik::cliente {
namespace {

std::string bloque(const std::string& ruta, const std::string& tamano, const std::string& atributos,
                   const std::string& cifrada) {
  return "Path = " + ruta + "\nSize = " + tamano + "\nPacked Size = \nModified = 2026-10-31 06:55:42.2910628\nAttributes = " +
         atributos + "\nCRC = \nEncrypted = " + cifrada + "\nMethod = LZMA2:12 7zAES:19\nBlock = 0\n\n";
}

std::string cabecera_sin_tipo(const std::string& propiedades, const std::string& bloques) {
  return "\n7-Zip 26.05 (x64) : Copyright (c) 1999-2026 Igor Pavlov : 2026-10-21\n\n"
         "Scanning the drive for archives:\n1 file, 270 bytes (1 KiB)\n\n"
         "Listing archive: C:\\x\\prueba.7z\n\n\nEnter password (will not be echoed):\n--\n"
         "Path = C:\\x\\prueba.7z\n" +
         propiedades + "\n----------\n" + bloques;
}

std::string con_cabecera(const std::string& propiedades, const std::string& bloques) {
  return cabecera_sin_tipo("Type = 7z\n" + propiedades, bloques);
}

std::string lista_buena() {
  return con_cabecera("Physical Size = 270\n", bloque("sub", "0", "D", "-") + bloque("a.txt", "10", "A", "+") +
                                                   bloque("sub\\b.txt", "4", "A", "+"));
}

}

TEST_CASE("leer_lista_de_7zip lee la lista real de un 7z con nombres cifrados") {
  const auto resultado = leer_lista_de_7zip(lista_buena());
  REQUIRE(resultado.has_value());
  const auto& lista = resultado.value();
  REQUIRE(lista.entradas.size() == 3);
  CHECK(lista.entradas[0].carpeta);
  CHECK(lista.entradas[0].ruta == "sub");
  CHECK(lista.entradas[0].tamano == 0);
  CHECK_FALSE(lista.entradas[1].carpeta);
  CHECK(lista.entradas[1].ruta == "a.txt");
  CHECK(lista.entradas[1].tamano == 10);
  CHECK(lista.entradas[1].cifrada);
  CHECK(lista.entradas[2].ruta == "sub\\b.txt");
  CHECK(lista.entradas[2].tamano == 4);
  CHECK(lista.archivos == 2);
  CHECK(lista.bytes == 14);
  CHECK(lista.cifrado);
  CHECK_FALSE(lista.enlaces);
}

TEST_CASE("leer_lista_de_7zip lee la lista real de un ZIP con fines de linea de Windows") {
  const std::string salida =
      "\n7-Zip 26.05 (x64) : Copyright (c) 1999-2026 Igor Pavlov : 2026-10-21\r\n\r\n"
      "Scanning the drive for archives:\r\n1 file, 432 bytes (1 KiB)\r\n\r\n"
      "Listing archive: enc.zip\r\n\r\n--\r\nPath = enc.zip\r\nType = zip\r\n"
      "Physical Size = 432\r\n\r\n----------\r\n"
      "Path = a.txt\r\nFolder = -\r\nSize = 10\r\nPacked Size = 22\r\n"
      "Modified = 2026-10-31 06:55:42.2900993\r\nCreated = \r\nAccessed = \r\n"
      "Attributes = A\r\nEncrypted = +\r\nComment = \r\nCRC = ACDF4206\r\n"
      "Method = ZipCrypto Store\r\nCharacteristics = NTFS : Encrypt\r\n"
      "Host OS = FAT\r\nVersion = 20\r\nVolume Index = 0\r\nOffset = 0\r\n\r\n"
      "Path = sub\r\nFolder = +\r\nSize = 0\r\nPacked Size = 0\r\n"
      "Modified = 2026-10-31 06:55:42.2834178\r\nCreated = \r\nAccessed = \r\n"
      "Attributes = D\r\nEncrypted = -\r\nComment = \r\nCRC = \r\nMethod = Store\r\n"
      "Characteristics = NTFS\r\nHost OS = FAT\r\nVersion = 20\r\nVolume Index = 0\r\n"
      "Offset = 57\r\n\r\nPath = sub\\b.txt\r\nFolder = -\r\nSize = 4\r\n"
      "Packed Size = 16\r\nModified = 2026-10-31 06:55:42.2910628\r\nCreated = \r\n"
      "Accessed = \r\nAttributes = A\r\nEncrypted = +\r\nComment = \r\n"
      "CRC = 129AC23C\r\nMethod = ZipCrypto Store\r\nCharacteristics = NTFS : Encrypt\r\n"
      "Host OS = FAT\r\nVersion = 20\r\nVolume Index = 0\r\nOffset = 91\r\n\r\n";
  const auto resultado = leer_lista_de_7zip(salida);
  REQUIRE(resultado.has_value());
  const auto& lista = resultado.value();
  REQUIRE(lista.entradas.size() == 3);
  CHECK_FALSE(lista.entradas[0].carpeta);
  CHECK(lista.entradas[1].carpeta);
  CHECK(lista.entradas[2].ruta == "sub\\b.txt");
  CHECK(lista.archivos == 2);
  CHECK(lista.bytes == 14);
  CHECK(lista.cifrado);
}

TEST_CASE("leer_lista_de_7zip lee un RAR5 armado a mano") {
  const std::string bloques =
      "Path = hola.txt\nFolder = -\nSize = 4\nPacked Size = 16\n"
      "Modified = \nAttributes = A\nAlternate Stream = -\nEncrypted = +\n"
      "Solid = -\nComment = \nCRC = 1234ABCD\nHost OS = Windows\nMethod = Store\n\n"
      "Path = datos\\mapa.bin\nFolder = -\nSize = 2048\nPacked Size = 0\n"
      "Modified = \nAttributes = A\nAlternate Stream = -\nEncrypted = -\n"
      "Solid = -\nComment = \nCRC = \nHost OS = Windows\nMethod = Store\n\n";
  const auto resultado =
      leer_lista_de_7zip(cabecera_sin_tipo("Type = Rar5\nPhysical Size = 99\nSolid = -\nBlocks = 1\n", bloques));
  REQUIRE(resultado.has_value());
  const auto& lista = resultado.value();
  REQUIRE(lista.entradas.size() == 2);
  CHECK(lista.entradas[0].cifrada);
  CHECK_FALSE(lista.entradas[1].cifrada);
  CHECK(lista.archivos == 2);
  CHECK(lista.bytes == 2052);
  CHECK(lista.cifrado);
}

TEST_CASE("leer_lista_de_7zip marca enlaces y suma tamanos sin desbordar") {
  {
    const auto r = leer_lista_de_7zip(con_cabecera("", bloque("a.txt", "5", "AL", "+")));
    REQUIRE(r.has_value());
    CHECK(r->enlaces);
  }
  {
    const auto r = leer_lista_de_7zip(con_cabecera("", bloque("a", "5", "A lrwxrwxrwx", "-")));
    REQUIRE(r.has_value());
    CHECK(r->enlaces);
  }
  {
    const auto r = leer_lista_de_7zip(con_cabecera("", bloque("a", "5", "A -rw-r--r--", "-")));
    REQUIRE(r.has_value());
    CHECK_FALSE(r->enlaces);
  }
  {
    const auto r = leer_lista_de_7zip(
        con_cabecera("", "Path = x\nSize = 1\nSymbolic Link = \n\nPath = y\nSize = 1\nSymbolic Link = /etc\n\n"));
    REQUIRE(r.has_value());
    CHECK(r->enlaces);
  }
  {
    const auto r =
        leer_lista_de_7zip(con_cabecera("", bloque("vacia", "", "D", "-") + bloque("vacia\\a", "3", "A", "-")));
    REQUIRE(r.has_value());
    REQUIRE(r->entradas.size() == 2);
    CHECK(r->entradas[0].carpeta);
    CHECK(r->bytes == 3);
  }
  {
    const auto r =
        leer_lista_de_7zip(con_cabecera("", bloque("a", "4294967296", "A", "-") + bloque("b", "1", "A", "-")));
    REQUIRE(r.has_value());
    CHECK(r->bytes == 4294967297ull);
  }
  {
    const auto r = leer_lista_de_7zip(con_cabecera(
        "", bloque("a", "18446744073709551615", "A", "-") + bloque("b", "18446744073709551615", "A", "-")));
    REQUIRE(r.has_value());
    CHECK(r->bytes == UINT64_MAX);
  }
  {
    const auto r = leer_lista_de_7zip(con_cabecera("", ""));
    REQUIRE(r.has_value());
    CHECK(r->entradas.empty());
    CHECK(r->archivos == 0);
  }
}

TEST_CASE("leer_lista_de_7zip rechaza lineas raras y listas que mienten") {
  std::vector<std::string> malas;
  {
    std::string s = lista_buena();
    s.replace(s.find("a.txt"), 5, "a\tb.txt");
    malas.push_back(s);
  }
  malas.push_back(lista_buena() + "----------\n");
  malas.push_back(con_cabecera("Comment = \n{\n----------\nPath = falso\n}\n", bloque("a", "1", "A", "-")));
  malas.push_back("\n--\n" + lista_buena());
  malas.push_back("Enter password (will not be echoed):\n" + lista_buena());
  malas.push_back(con_cabecera("", "Path = a\nSize = 1\nPath = b\n\n"));
  malas.push_back(con_cabecera("", bloque("a", "1", "A", "-") + "Path = b\nSize = 1\n\n"));
  malas.push_back(con_cabecera("", bloque("a", "1", "A", "-") + "esto no tiene igual\n\n"));
  malas.push_back(con_cabecera("", "Size = 1\nPath = a\n\n"));
  for (const char* ruta : {"..\\a", "\\a", "C:a", "a/b", "con.txt", "COM1", "a.", "a ", "a\\\\b", "a\\..\\b", "a*b",
                           "a?b"}) {
    malas.push_back(con_cabecera("", bloque(ruta, "1", "A", "-")));
  }
  malas.push_back(con_cabecera("", bloque("A.txt", "1", "A", "-") + bloque("a.txt", "1", "A", "-")));
  malas.push_back(con_cabecera("", bloque("a", "1", "A", "-") + bloque("a\\b", "1", "A", "-")));
  malas.push_back(con_cabecera("", bloque("a\\b", "1", "A", "-") + bloque("a", "1", "A", "-")));
  for (const char* tamano : {"abc", "", "-1", "123456789012345678901", "18446744073709551616"}) {
    malas.push_back(con_cabecera("", bloque("a", tamano, "A", "-")));
  }
  malas.push_back(con_cabecera("Multivolume = +\n", bloque("a", "1", "A", "-")));
  malas.push_back(con_cabecera("Volumes = 2\n", bloque("a", "1", "A", "-")));
  malas.push_back(con_cabecera("", bloque(std::string(kMaximoLineaDe7zip, 'a'), "1", "A", "-")));
  malas.push_back(std::string(kMaximoSalidaDe7zip + 1, 'a'));
  {
    std::string s = lista_buena();
    s.erase(s.find("\n----------\n"), 12);
    malas.push_back(s);
  }
  malas.push_back(con_cabecera("", "Path = a\nSize = 1\nAlternate Stream = +\n\n"));
  malas.push_back(con_cabecera("", "Path = a\nSize = 1\nAnti = +\n\n"));
  malas.push_back(con_cabecera("", "Path = a\nSize = 1\nError = algo\n\n"));
  malas.push_back(con_cabecera("", bloque(std::string("a\xFF") + "b", "1", "A", "-")));
  for (std::size_t i = 0; i < malas.size(); ++i) {
    CAPTURE(i);
    CHECK_FALSE(leer_lista_de_7zip(malas[i]).has_value());
  }
}

TEST_CASE("es_contrasena_valida acepta UTF-8 y rechaza controles") {
  CHECK(es_contrasena_valida("clave"));
  CHECK(es_contrasena_valida("pa" "\xC3\xB1" "o"));
  CHECK(es_contrasena_valida(std::string(kMaximoBytesContrasenaComprimido, 'a')));
  CHECK_FALSE(es_contrasena_valida(""));
  CHECK_FALSE(es_contrasena_valida("a\nb"));
  CHECK_FALSE(es_contrasena_valida("a\rb"));
  CHECK_FALSE(es_contrasena_valida("a\tb"));
  CHECK_FALSE(es_contrasena_valida("a\x7F"));
  CHECK_FALSE(es_contrasena_valida("\xC2\x85" "a"));
  CHECK_FALSE(es_contrasena_valida("\xFF"));
  CHECK_FALSE(es_contrasena_valida(std::string(kMaximoBytesContrasenaComprimido + 1, 'a')));
  CHECK_FALSE(es_contrasena_valida(std::string("a\0b", 3)));
}

namespace {

constexpr std::uint64_t kAhoraMs = 1767225600000ull;
constexpr std::uint64_t kGiB = 1024ull * 1024 * 1024;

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

bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::array<std::uint8_t, 32> sha256_de(const std::wstring& ruta) {
  std::array<std::uint8_t, 32> resultado{};
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  std::ifstream entrada(ruta.c_str(), std::ios::binary);
  std::vector<char> bloque_leido(65536);
  while (entrada) {
    entrada.read(bloque_leido.data(), static_cast<std::streamsize>(bloque_leido.size()));
    const std::streamsize leidos = entrada.gcount();
    if (leidos > 0) {
      mbedtls_sha256_update(&ctx, reinterpret_cast<const unsigned char*>(bloque_leido.data()),
                            static_cast<std::size_t>(leidos));
    }
  }
  mbedtls_sha256_finish(&ctx, resultado.data());
  mbedtls_sha256_free(&ctx);
  return resultado;
}

void borrar_recursivo(const std::wstring& carpeta) {
  WIN32_FIND_DATAW datos{};
  const HANDLE h = FindFirstFileW((carpeta + L"\\*").c_str(), &datos);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      const std::wstring nombre = datos.cFileName;
      if (nombre == L"." || nombre == L"..") {
        continue;
      }
      const std::wstring completo = carpeta + L"\\" + nombre;
      const DWORD atributos = datos.dwFileAttributes;
      if ((atributos & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        if ((atributos & FILE_ATTRIBUTE_DIRECTORY) != 0) {
          RemoveDirectoryW(completo.c_str());
        } else {
          DeleteFileW(completo.c_str());
        }
      } else if ((atributos & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        borrar_recursivo(completo);
      } else {
        SetFileAttributesW(completo.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(completo.c_str());
      }
    } while (FindNextFileW(h, &datos) != 0);
    FindClose(h);
  }
  RemoveDirectoryW(carpeta.c_str());
}

struct CarpetaTemporal {
  std::wstring ruta;
  explicit CarpetaTemporal(const std::wstring& etiqueta) {
    static LONG contador = 0;
    std::array<wchar_t, MAX_PATH> temporal{};
    GetTempPathW(static_cast<DWORD>(temporal.size()), temporal.data());
    ruta = std::wstring(temporal.data()) + L"ventrik_cp_" + etiqueta + L"_" + std::to_wstring(GetCurrentProcessId()) +
           L"_" + std::to_wstring(InterlockedIncrement(&contador));
    crear_carpetas(ruta);
  }
  ~CarpetaTemporal() { borrar_recursivo(ruta); }
  CarpetaTemporal(const CarpetaTemporal&) = delete;
  CarpetaTemporal& operator=(const CarpetaTemporal&) = delete;
};

std::string cabecera_cvd(std::uint64_t fecha_s) {
  std::string texto = "ClamAV-VDB:01 Jan 2026 00-00 +0000:100:5000000:90:00112233445566778899aabbccddeeff:AAAA:prueba:" +
                      std::to_string(fecha_s);
  texto.resize(512, ' ');
  texto.append(2048, 'x');
  return texto;
}

void escribir_base(const std::wstring& carpeta) {
  crear_carpetas(carpeta);
  const std::string contenido = cabecera_cvd(kAhoraMs / 1000);
  for (const wchar_t* nombre : {L"\\main.cvd", L"\\daily.cvd", L"\\bytecode.cvd"}) {
    escribir_bytes(carpeta + nombre, contenido);
  }
}

std::size_t corridas(const std::wstring& carpeta) {
  std::size_t cantidad = 0;
  WIN32_FIND_DATAW datos{};
  const HANDLE h = FindFirstFileW((carpeta + L"\\*").c_str(), &datos);
  if (h == INVALID_HANDLE_VALUE) {
    return 0;
  }
  do {
    const std::wstring nombre = datos.cFileName;
    bool valido = nombre.size() == 17 && nombre[0] == L'p';
    for (std::size_t i = 1; valido && i < nombre.size(); ++i) {
      valido = (nombre[i] >= L'0' && nombre[i] <= L'9') || (nombre[i] >= L'a' && nombre[i] <= L'f');
    }
    if (valido) {
      ++cantidad;
    }
  } while (FindNextFileW(h, &datos) != 0);
  FindClose(h);
  return cantidad;
}

struct Banco {
  CarpetaTemporal siete{L"7z"};
  CarpetaTemporal clam{L"clam"};
  CarpetaTemporal base{L"base"};
  CarpetaTemporal trabajo{L"trab"};
  CarpetaTemporal temporales{L"tmp"};
  CarpetaTemporal datos{L"datos"};
  std::array<antivirus::HuellaFija, 1> huellas_7z{};
  std::array<antivirus::HuellaFija, 2> huellas_clam{};
  bool listo = false;

  Banco() {
    const std::wstring origen = carpeta_del_exe() + L"\\clamav_falso.exe";
    const std::wstring siete_exe = siete.ruta + L"\\7z.exe";
    const std::wstring clamscan = clam.ruta + L"\\clamscan.exe";
    const std::wstring freshclam = clam.ruta + L"\\freshclam.exe";
    for (const std::wstring* destino : {&siete_exe, &clamscan, &freshclam}) {
      if (CopyFileW(origen.c_str(), destino->c_str(), FALSE) == 0) {
        return;
      }
    }
    huellas_7z[0] = antivirus::HuellaFija{L"7z.exe", sha256_de(siete_exe)};
    huellas_clam[0] = antivirus::HuellaFija{L"clamscan.exe", sha256_de(clamscan)};
    huellas_clam[1] = antivirus::HuellaFija{L"freshclam.exe", sha256_de(freshclam)};
    escribir_base(base.ruta);
    modo_clamav("limpio");
    listo = true;
  }
  Banco(const Banco&) = delete;
  Banco& operator=(const Banco&) = delete;

  antivirus::Opciones opciones_clamav() const {
    antivirus::Opciones o;
    o.clamav = antivirus::Programas{clam.ruta,
                                    gsl::span<const antivirus::HuellaFija>(huellas_clam.data(), huellas_clam.size())};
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

  antivirus::Entorno entorno(std::uint64_t memoria = 8 * kGiB, unsigned nucleos = 4, bool voz = false) const {
    antivirus::Entorno e;
    e.memoria_libre = [memoria]() { return memoria; };
    e.memoria_total = []() { return 16 * kGiB; };
    e.nucleos = [nucleos]() { return nucleos; };
    e.alguien_en_la_voz = [voz]() { return voz; };
    e.ahora_ms = []() { return kAhoraMs; };
    return e;
  }

  void modo_clamav(const std::string& modo) const { escribir_bytes(trabajo.ruta + L"\\ventrik_falso.txt", modo); }

  OpcionesDeComprimido opciones() const {
    OpcionesDeComprimido o;
    o.siete_zip = antivirus::Programas{siete.ruta,
                                       gsl::span<const antivirus::HuellaFija>(huellas_7z.data(), huellas_7z.size())};
    o.carpeta_temporal = temporales.ruta;
    o.tiempo_de_lista = std::chrono::milliseconds(10000);
    o.tiempo_de_abrir = std::chrono::milliseconds(10000);
    o.cada_cuanto_mirar_el_disco = std::chrono::milliseconds(10);
    o.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 100 * kGiB; };
    return o;
  }

  std::wstring comprimido(const std::string& contenido) const {
    const std::wstring ruta = datos.ruta + L"\\prueba.7z";
    escribir_bytes(ruta, contenido);
    return ruta;
  }
};

struct Corrida {
  Revisado revisado;
  std::vector<Etapa> etapas;
};

Corrida revisar_con(antivirus::Antivirus& av, const std::wstring& archivo, std::string_view contrasena,
                    const OpcionesDeComprimido& o, const std::atomic<bool>* cancelar = nullptr) {
  Corrida c;
  const cifrado::Secreto secreto = cifrado::secreto_de(contrasena);
  c.revisado = revisar_comprimido(archivo, secreto, av, o, [&c](Etapa e) { c.etapas.push_back(e); }, cancelar);
  return c;
}

Corrida revisar(const Banco& b, const std::wstring& archivo, std::string_view contrasena, const OpcionesDeComprimido& o,
                const antivirus::Entorno& e, const std::atomic<bool>* cancelar = nullptr) {
  const auto av = antivirus::clamav(b.opciones_clamav(), e);
  return revisar_con(*av, archivo, contrasena, o, cancelar);
}

void poner16(std::vector<std::uint8_t>& bufer, std::uint16_t valor) {
  bufer.push_back(static_cast<std::uint8_t>(valor));
  bufer.push_back(static_cast<std::uint8_t>(valor >> 8));
}

void poner32(std::vector<std::uint8_t>& bufer, std::uint32_t valor) {
  bufer.push_back(static_cast<std::uint8_t>(valor));
  bufer.push_back(static_cast<std::uint8_t>(valor >> 8));
  bufer.push_back(static_cast<std::uint8_t>(valor >> 16));
  bufer.push_back(static_cast<std::uint8_t>(valor >> 24));
}

bool hacer_union(const std::wstring& punto, const std::wstring& destino) {
  const std::wstring sustituto = L"\\??\\" + destino;
  const std::uint16_t largo_sustituto = static_cast<std::uint16_t>(sustituto.size() * sizeof(wchar_t));
  const std::uint16_t largo_ruta = static_cast<std::uint16_t>(largo_sustituto + 2 * sizeof(wchar_t));
  std::vector<std::uint8_t> bufer;
  poner32(bufer, IO_REPARSE_TAG_MOUNT_POINT);
  poner16(bufer, static_cast<std::uint16_t>(8 + largo_ruta));
  poner16(bufer, 0);
  poner16(bufer, 0);
  poner16(bufer, largo_sustituto);
  poner16(bufer, static_cast<std::uint16_t>(largo_sustituto + sizeof(wchar_t)));
  poner16(bufer, 0);
  for (const wchar_t letra : sustituto) {
    poner16(bufer, static_cast<std::uint16_t>(letra));
  }
  poner16(bufer, 0);
  poner16(bufer, 0);
  const HANDLE h = CreateFileW(punto.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  DWORD devueltos = 0;
  const BOOL bien = DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, bufer.data(), static_cast<DWORD>(bufer.size()),
                                    nullptr, 0, &devueltos, nullptr);
  CloseHandle(h);
  return bien != 0;
}

}

TEST_CASE("Un comprimido limpio con la contrasena buena queda listo y trabado hasta que se suelta") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  Corrida c = revisar(b, archivo, "clave", b.opciones(), b.entorno());
  REQUIRE(c.revisado.motivo == Motivo::listo);
  CHECK(c.revisado.trabado);
  CHECK(c.revisado.tamano == 11);
  REQUIRE(c.etapas.size() == 2);
  CHECK(c.etapas[0] == Etapa::abriendo);
  CHECK(c.etapas[1] == Etapa::analizando);
  HANDLE h = CreateFileW(archivo.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(h == INVALID_HANDLE_VALUE);
  c.revisado.trabado.reset();
  h = CreateFileW(archivo.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                  FILE_ATTRIBUTE_NORMAL, nullptr);
  CHECK(h != INVALID_HANDLE_VALUE);
  if (h != INVALID_HANDLE_VALUE) {
    CloseHandle(h);
  }
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Con un virus adentro no se manda") {
  Banco b;
  REQUIRE(b.listo);
  b.modo_clamav("virus");
  const Corrida c = revisar(b, b.comprimido("bien\nclave\n"), "clave", b.opciones(), b.entorno());
  CHECK(c.revisado.motivo == Motivo::virus);
  CHECK_FALSE(c.revisado.trabado);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Lo encriptado adentro no se manda") {
  Banco b;
  REQUIRE(b.listo);
  b.modo_clamav("encriptado");
  const Corrida c = revisar(b, b.comprimido("bien\nclave\n"), "clave", b.opciones(), b.entorno());
  CHECK(c.revisado.motivo == Motivo::no_se_pudo);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("La contrasena equivocada se avisa") {
  Banco b;
  REQUIRE(b.listo);
  const Corrida c = revisar(b, b.comprimido("bien\nclave\n"), "otra", b.opciones(), b.entorno());
  CHECK(c.revisado.motivo == Motivo::contrasena_equivocada);
  CHECK_FALSE(c.revisado.trabado);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Una contrasena vacia o con saltos de linea se rechaza sin abrir nada") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  for (const std::string& contrasena : {std::string(), std::string("a\nb")}) {
    const Corrida c = revisar(b, archivo, contrasena, b.opciones(), b.entorno());
    CHECK(c.revisado.motivo == Motivo::contrasena_invalida);
    CHECK(c.etapas.empty());
  }
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Las bombas de compresion no se abren") {
  Banco b;
  REQUIRE(b.listo);
  for (const char* contenido : {"bomba_lista\nclave\n", "muchos\nclave\n"}) {
    CAPTURE(contenido);
    const Corrida c = revisar(b, b.comprimido(contenido), "clave", b.opciones(), b.entorno());
    CHECK(c.revisado.motivo == Motivo::bomba);
    CHECK(corridas(b.temporales.ruta) == 0);
  }
}

TEST_CASE("Los enlaces no pasan, en la lista o en el disco") {
  Banco b;
  REQUIRE(b.listo);
  for (const char* contenido : {"enlace_lista\nclave\n", "enlace_duro\nclave\n", "union\nclave\n"}) {
    CAPTURE(contenido);
    const Corrida c = revisar(b, b.comprimido(contenido), "clave", b.opciones(), b.entorno());
    CHECK(c.revisado.motivo == Motivo::enlaces);
    CHECK(corridas(b.temporales.ruta) == 0);
  }
}

TEST_CASE("Lo abierto tiene que ser exactamente lo de la lista") {
  Banco b;
  REQUIRE(b.listo);
  for (const char* contenido : {"miente\nclave\n", "sobra\nclave\n", "falta\nclave\n"}) {
    CAPTURE(contenido);
    const Corrida c = revisar(b, b.comprimido(contenido), "clave", b.opciones(), b.entorno());
    CHECK(c.revisado.motivo == Motivo::no_se_pudo);
    CHECK(corridas(b.temporales.ruta) == 0);
  }
}

TEST_CASE("Si 7-Zip pregunta otra cosa, escribe basura o no termina, no se manda") {
  Banco b;
  REQUIRE(b.listo);
  for (const char* contenido : {"pide_si\nclave\n", "basura\nclave\n"}) {
    CAPTURE(contenido);
    const Corrida c = revisar(b, b.comprimido(contenido), "clave", b.opciones(), b.entorno());
    CHECK(c.revisado.motivo == Motivo::no_se_pudo);
  }
  OpcionesDeComprimido o = b.opciones();
  o.tiempo_de_abrir = std::chrono::milliseconds(1000);
  const auto inicio = std::chrono::steady_clock::now();
  const Corrida c = revisar(b, b.comprimido("tarda\nclave\n"), "clave", o, b.entorno());
  CHECK(c.revisado.motivo == Motivo::no_se_pudo);
  CHECK(std::chrono::steady_clock::now() - inicio < std::chrono::seconds(10));
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Si el disco baja mas de lo que decia la lista, se corta") {
  Banco b;
  REQUIRE(b.listo);
  OpcionesDeComprimido o = b.opciones();
  const auto llamadas = std::make_shared<int>(0);
  o.espacio_libre = [llamadas](const std::wstring&) -> std::uint64_t {
    return (*llamadas)++ == 0 ? 100 * kGiB : 90 * kGiB;
  };
  const Corrida c = revisar(b, b.comprimido("llena\nclave\n"), "clave", o, b.entorno());
  CHECK(c.revisado.motivo == Motivo::bomba);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Sin lugar en el disco no se abre") {
  Banco b;
  REQUIRE(b.listo);
  OpcionesDeComprimido o = b.opciones();
  o.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 512ull * 1024 * 1024; };
  const Corrida c = revisar(b, b.comprimido("bien\nclave\n"), "clave", o, b.entorno());
  CHECK(c.revisado.motivo == Motivo::sin_espacio);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Sin 7-Zip o con un 7-Zip cambiado no se analiza") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  OpcionesDeComprimido o = b.opciones();
  o.siete_zip.carpeta = b.siete.ruta + L"\\no_esta";
  CHECK(revisar(b, archivo, "clave", o, b.entorno()).revisado.motivo == Motivo::sin_7zip);
  escribir_bytes(b.siete.ruta + L"\\extra.dll", "x");
  CHECK(revisar(b, archivo, "clave", b.opciones(), b.entorno()).revisado.motivo == Motivo::sin_7zip);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Sin base de virus la pide y, si no llega, lo dice") {
  Banco b;
  REQUIRE(b.listo);
  DeleteFileW((b.base.ruta + L"\\daily.cvd").c_str());
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  OpcionesDeComprimido o = b.opciones();
  const Corrida sin = revisar(b, archivo, "clave", o, b.entorno());
  CHECK(sin.revisado.motivo == Motivo::sin_base);
  REQUIRE(sin.etapas.size() == 1);
  CHECK(sin.etapas[0] == Etapa::bajando_base);
  o.conseguir_base = [&b]() {
    escribir_base(b.base.ruta);
    return true;
  };
  Corrida con = revisar(b, archivo, "clave", o, b.entorno());
  CHECK(con.revisado.motivo == Motivo::listo);
  REQUIRE(con.etapas.size() == 3);
  CHECK(con.etapas[0] == Etapa::bajando_base);
  CHECK(con.etapas[1] == Etapa::abriendo);
  CHECK(con.etapas[2] == Etapa::analizando);
  con.revisado.trabado.reset();
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Poca memoria o un solo nucleo en la voz no analizan") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  CHECK(revisar(b, archivo, "clave", b.opciones(), b.entorno(256ull * 1024 * 1024)).revisado.motivo ==
        Motivo::sin_memoria);
  CHECK(revisar(b, archivo, "clave", b.opciones(), b.entorno(8 * kGiB, 1, true)).revisado.motivo ==
        Motivo::un_nucleo_en_voz);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Cancelar antes de abrir no abre nada") {
  Banco b;
  REQUIRE(b.listo);
  const std::atomic<bool> cancelar{true};
  const Corrida c = revisar(b, b.comprimido("bien\nclave\n"), "clave", b.opciones(), b.entorno(), &cancelar);
  CHECK(c.revisado.motivo == Motivo::cancelado);
  CHECK(c.etapas.empty());
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Un 7z sin contrasena en la cabecera: 7-Zip dice si la pide") {
  Banco b;
  REQUIRE(b.listo);
  CHECK(siete_zip_pide_contrasena(b.comprimido("bien\nclave\n"), b.opciones()));
  CHECK(siete_zip_pide_contrasena(b.comprimido("bien\n"), b.opciones()));
  CHECK_FALSE(siete_zip_pide_contrasena(b.comprimido("sin_cifrar\n"), b.opciones()));
  CHECK_FALSE(siete_zip_pide_contrasena(b.comprimido("basura\n"), b.opciones()));
  auto sin_huellas = b.opciones();
  sin_huellas.siete_zip.huellas = {};
  CHECK_FALSE(siete_zip_pide_contrasena(b.comprimido("bien\nclave\n"), sin_huellas));
  CHECK(corridas(b.temporales.ruta) == 0);
  const auto lista = [](antivirus::FinDeCaja fin, std::uint32_t codigo, std::string salida, std::string errores) {
    antivirus::ResultadoDeCaja r;
    r.fin = fin;
    r.codigo = codigo;
    r.salida = std::move(salida);
    r.errores = std::move(errores);
    return pide_contrasena_segun_la_lista(r);
  };
  CHECK_FALSE(lista(antivirus::FinDeCaja::tiempo, 0, "", "Wrong password"));
  CHECK(lista(antivirus::FinDeCaja::termino, 2, "", "ERROR: x.7z : Cannot open encrypted archive. Wrong password?"));
  CHECK(lista(antivirus::FinDeCaja::termino, 255, "Enter password (will not be echoed):", "Break signaled"));
  CHECK_FALSE(lista(antivirus::FinDeCaja::termino, 2, "Archive size: 100\n", "Error code"));
  CHECK_FALSE(lista(antivirus::FinDeCaja::termino, 0, "esto no es una lista", ""));
}

TEST_CASE("La carpeta temporal desaparece siempre y solo se borra lo suyo") {
  Banco b;
  REQUIRE(b.listo);
  crear_carpetas(b.temporales.ruta + L"\\p0123456789abcdef");
  escribir_bytes(b.temporales.ruta + L"\\p0123456789abcdef\\viejo.txt", "x");
  crear_carpetas(b.temporales.ruta + L"\\otra_cosa");
  escribir_bytes(b.temporales.ruta + L"\\otra_cosa\\no_tocar.txt", "x");
  Corrida c = revisar(b, b.comprimido("bien\nclave\n"), "clave", b.opciones(), b.entorno());
  CHECK(c.revisado.motivo == Motivo::listo);
  c.revisado.trabado.reset();
  CHECK_FALSE(existe(b.temporales.ruta + L"\\p0123456789abcdef"));
  CHECK(existe(b.temporales.ruta + L"\\otra_cosa\\no_tocar.txt"));
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Vaciar los temporales no sigue puntos de montaje") {
  Banco b;
  REQUIRE(b.listo);
  const CarpetaTemporal afuera{L"afuera"};
  escribir_bytes(afuera.ruta + L"\\testigo.txt", "x");
  const std::wstring corrida = b.temporales.ruta + L"\\pfedcba9876543210";
  crear_carpetas(corrida + L"\\junta");
  escribir_bytes(corrida + L"\\a.txt", "y");
  if (!hacer_union(corrida + L"\\junta", afuera.ruta)) {
    MESSAGE("No se pudo crear el punto de montaje: se saltea");
    return;
  }
  vaciar_temporales_de_comprimidos(b.temporales.ruta);
  CHECK_FALSE(existe(corrida));
  CHECK(existe(afuera.ruta + L"\\testigo.txt"));
}

namespace {

std::wstring carpeta_7zip_real() { return carpeta_del_exe() + L"\\7zip"; }

bool hay_7zip_real() {
  return antivirus::comprobar_programas(antivirus::Programas{carpeta_7zip_real(), antivirus::huellas_de_7zip()}) ==
         antivirus::Problema::ninguno;
}

void armar_con_7zip(const std::vector<std::wstring>& argumentos, const std::wstring& carpeta) {
  antivirus::PedidoDeCaja pedido;
  pedido.programa = carpeta_7zip_real() + L"\\7z.exe";
  pedido.argumentos = argumentos;
  pedido.carpeta_de_trabajo = carpeta;
  pedido.carpeta_escribible = carpeta;
  pedido.tiempo_maximo = std::chrono::milliseconds(60000);
  const antivirus::ResultadoDeCaja r = antivirus::correr_en_caja(pedido);
  CAPTURE(r.salida);
  CAPTURE(r.errores);
  REQUIRE(r.fin == antivirus::FinDeCaja::termino);
  REQUIRE(r.codigo == 0);
}

OpcionesDeComprimido opciones_reales(const Banco& b) {
  OpcionesDeComprimido o = b.opciones();
  o.siete_zip = antivirus::Programas{carpeta_7zip_real(), antivirus::huellas_de_7zip()};
  o.tiempo_de_lista = std::chrono::milliseconds(60000);
  o.tiempo_de_abrir = std::chrono::milliseconds(60000);
  return o;
}

std::wstring armar_fuente(const Banco& b) {
  const std::wstring fuente = b.datos.ruta + L"\\fuente";
  crear_carpetas(fuente + L"\\sub");
  escribir_bytes(fuente + L"\\a.txt", "hola mundo");
  escribir_bytes(fuente + L"\\sub\\b.txt", "chau");
  escribir_bytes(fuente + L"\\ma" + static_cast<wchar_t>(0xF1) + L"ana.txt", "con enie");
  return fuente;
}

void poner_vint(std::string& s, std::uint64_t v) {
  while (v >= 0x80) {
    s.push_back(static_cast<char>((v & 0x7F) | 0x80));
    v >>= 7;
  }
  s.push_back(static_cast<char>(v));
}

void poner_u32(std::string& s, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    s.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
  }
}

std::uint32_t crc32_de(const std::string& s) {
  return static_cast<std::uint32_t>(
      mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(s.data()), s.size()));
}

std::string cabecera_rar5(const std::string& cuerpo) {
  std::string tamano;
  poner_vint(tamano, cuerpo.size());
  std::string resultado;
  poner_u32(resultado, crc32_de(tamano + cuerpo));
  return resultado + tamano + cuerpo;
}

std::string rar5(bool cifrado) {
  std::string firma;
  for (const int byte : {0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00}) {
    firma.push_back(static_cast<char>(byte));
  }
  std::string principal;
  poner_vint(principal, 1);
  poner_vint(principal, 0);
  poner_vint(principal, 0);
  const std::string datos = cifrado ? std::string(16, '\x5A') : std::string("hola");
  std::string extra;
  if (cifrado) {
    std::string registro;
    poner_vint(registro, 1);
    poner_vint(registro, 0);
    poner_vint(registro, 1);
    registro.push_back(static_cast<char>(15));
    registro.append(16, '\x11');
    registro.append(16, '\x22');
    registro.append(12, '\x33');
    poner_vint(extra, registro.size());
    extra += registro;
  }
  std::string archivo;
  poner_vint(archivo, 2);
  poner_vint(archivo, cifrado ? 3u : 2u);
  if (cifrado) {
    poner_vint(archivo, extra.size());
  }
  poner_vint(archivo, datos.size());
  poner_vint(archivo, 4);
  poner_vint(archivo, 4);
  poner_vint(archivo, 0x20);
  poner_u32(archivo, crc32_de("hola"));
  poner_vint(archivo, 0);
  poner_vint(archivo, 0);
  poner_vint(archivo, 8);
  archivo += "hola.txt";
  archivo += extra;
  std::string fin;
  poner_vint(fin, 5);
  poner_vint(fin, 0);
  poner_vint(fin, 0);
  return firma + cabecera_rar5(principal) + cabecera_rar5(archivo) + datos + cabecera_rar5(fin);
}

std::string rar4(bool archivo_cifrado, bool cabeceras_cifradas) {
  const auto u16 = [](std::string& s, std::uint16_t v) {
    s.push_back(static_cast<char>(v & 0xFFu));
    s.push_back(static_cast<char>((v >> 8u) & 0xFFu));
  };
  std::string salida("Rar!\x1A\x07\x00", 7);
  u16(salida, 0);
  salida.push_back(static_cast<char>(0x73));
  u16(salida, static_cast<std::uint16_t>(cabeceras_cifradas ? 0x0080 : 0x0000));
  u16(salida, 13);
  u16(salida, 0);
  poner_u32(salida, 0);
  u16(salida, 0);
  salida.push_back(static_cast<char>(0x74));
  u16(salida, static_cast<std::uint16_t>(0x8000 | (archivo_cifrado ? 0x0004 : 0x0000)));
  u16(salida, 40);
  poner_u32(salida, 4);
  poner_u32(salida, 4);
  salida.push_back(static_cast<char>(2));
  poner_u32(salida, 0);
  poner_u32(salida, 0);
  salida.push_back(static_cast<char>(29));
  salida.push_back(static_cast<char>(0x30));
  u16(salida, 8);
  poner_u32(salida, 0x20);
  salida.append("hola.txt");
  salida.append("hola");
  return salida;
}

std::wstring armar(const Banco& b, const std::wstring& nombre, const std::vector<std::wstring>& extra,
                   const std::wstring& fuente) {
  const std::wstring ruta = b.datos.ruta + L"\\" + nombre;
  std::vector<std::wstring> argumentos{L"a"};
  argumentos.insert(argumentos.end(), extra.begin(), extra.end());
  argumentos.push_back(ruta);
  argumentos.push_back(fuente + L"\\*");
  armar_con_7zip(argumentos, b.datos.ruta);
  return ruta;
}

}

TEST_CASE("7-Zip de verdad: ZIP y 7z con y sin contrasena quedan listos") {
  if (!hay_7zip_real()) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Banco b;
  REQUIRE(b.listo);
  const std::wstring fuente = armar_fuente(b);
  const std::vector<std::pair<std::wstring, std::vector<std::wstring>>> casos{
      {L"zipcrypto.zip", {L"-tzip", L"-pclave1"}},
      {L"aes.zip", {L"-tzip", L"-mem=AES256", L"-pclave1"}},
      {L"plano.zip", {L"-tzip"}},
      {L"visible.7z", {L"-t7z", L"-pclave1"}},
      {L"oculto.7z", {L"-t7z", L"-pclave1", L"-mhe=on"}}};
  for (std::size_t i = 0; i < casos.size(); ++i) {
    CAPTURE(i);
    const std::wstring ruta = armar(b, casos[i].first, casos[i].second, fuente);
    Corrida c = revisar(b, ruta, "clave1", opciones_reales(b), b.entorno());
    CHECK(c.revisado.motivo == Motivo::listo);
    CHECK(corridas(b.temporales.ruta) == 0);
    c.revisado.trabado.reset();
  }
}

TEST_CASE("7-Zip de verdad: la contrasena equivocada se avisa en ZIP y en 7z con nombres cifrados") {
  if (!hay_7zip_real()) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Banco b;
  REQUIRE(b.listo);
  const std::wstring fuente = armar_fuente(b);
  for (const std::wstring& ruta : {armar(b, L"zipcrypto.zip", {L"-tzip", L"-pclave1"}, fuente),
                                   armar(b, L"oculto.7z", {L"-t7z", L"-pclave1", L"-mhe=on"}, fuente)}) {
    const Corrida c = revisar(b, ruta, "otra", opciones_reales(b), b.entorno());
    CHECK(c.revisado.motivo == Motivo::contrasena_equivocada);
    CHECK(corridas(b.temporales.ruta) == 0);
  }
}

TEST_CASE("7-Zip de verdad: una contrasena con enie pasa por el cano en UTF-8") {
  if (!hay_7zip_real()) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Banco b;
  REQUIRE(b.listo);
  const std::wstring fuente = armar_fuente(b);
  const std::wstring ruta =
      armar(b, L"enie.7z", {L"-t7z", L"-ppa" + std::wstring(1, static_cast<wchar_t>(0xF1)) + L"o", L"-mhe=on"}, fuente);
  Corrida buena = revisar(b, ruta, "pa" "\xC3\xB1" "o", opciones_reales(b), b.entorno());
  CHECK(buena.revisado.motivo == Motivo::listo);
  buena.revisado.trabado.reset();
  const Corrida mala = revisar(b, ruta, "pano", opciones_reales(b), b.entorno());
  CHECK(mala.revisado.motivo == Motivo::contrasena_equivocada);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("7-Zip de verdad: un 7z con contrasena se reconoce aunque la cabecera no lo diga") {
  if (!hay_7zip_real()) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Banco b;
  REQUIRE(b.listo);
  const std::wstring fuente = armar_fuente(b);
  const std::wstring visible = armar(b, L"visible.7z", {L"-t7z", L"-pclave1"}, fuente);
  const std::wstring oculto = armar(b, L"oculto.7z", {L"-t7z", L"-pclave1", L"-mhe=on"}, fuente);
  const std::wstring plano = armar(b, L"plano.7z", {L"-t7z"}, fuente);
  for (const std::wstring& ruta : {visible, oculto, plano}) {
    cifrado::Secreto leido;
    REQUIRE(leer_archivo(ruta, 4096 * 1024, leido) == LecturaArchivo::leido);
    const gsl::span<const std::uint8_t> cabecera = leido.bytes().first(std::min<std::size_t>(4096, leido.size()));
    CHECK(tipos::contrasena_por_cabecera(tipos::reconocer(cabecera).real, cabecera) == tipos::Contrasena::no_se_sabe);
  }
  CHECK(siete_zip_pide_contrasena(visible, opciones_reales(b)));
  CHECK(siete_zip_pide_contrasena(oculto, opciones_reales(b)));
  CHECK_FALSE(siete_zip_pide_contrasena(plano, opciones_reales(b)));
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("7-Zip de verdad: un ZIP con contrasena dentro de un 7z sin contrasena" * doctest::timeout(300)) {
  if (!hay_7zip_real()) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Banco b;
  REQUIRE(b.listo);
  const std::wstring fuente = armar_fuente(b);
  const std::wstring fuente2 = b.datos.ruta + L"\\fuente2";
  crear_carpetas(fuente2);
  armar_con_7zip({L"a", L"-tzip", L"-pclave1", fuente2 + L"\\adentro.zip", fuente + L"\\*"}, b.datos.ruta);
  const std::wstring afuera = armar(b, L"afuera.7z", {L"-t7z"}, fuente2);
  Corrida falso = revisar(b, afuera, "lo que sea", opciones_reales(b), b.entorno());
  CHECK(falso.revisado.motivo == Motivo::listo);
  falso.revisado.trabado.reset();
  const std::wstring carpeta_clam = carpeta_del_exe() + L"\\clamav";
  std::array<wchar_t, MAX_PATH> completa{};
  const DWORD largo = GetFullPathNameW((carpeta_del_exe() + L"\\..\\..\\base_de_virus").c_str(),
                                       static_cast<DWORD>(completa.size()), completa.data(), nullptr);
  const std::wstring base(completa.data(), largo < completa.size() ? largo : 0);
  if (!existe(carpeta_clam + L"\\clamscan.exe") || !existe(base + L"\\main.cvd")) {
    MESSAGE("Sin ClamAV de verdad: se saltea la parte real");
    return;
  }
  const CarpetaTemporal trabajo_real{L"real"};
  antivirus::Opciones real;
  real.clamav = antivirus::Programas{carpeta_clam, antivirus::huellas_de_clamav()};
  real.carpeta_base = base;
  real.carpeta_trabajo = trabajo_real.ruta;
  real.techo_de_memoria = 3 * kGiB;
  const auto av = antivirus::clamav(real, antivirus::entorno_de_la_pc(nullptr));
  const Corrida c = revisar_con(*av, afuera, "lo que sea", opciones_reales(b));
  CHECK(c.revisado.motivo == Motivo::no_se_pudo);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("El reconocedor de cabeceras ve los RAR 4 y 5 armados a mano y si tienen contrasena") {
  const auto ver = [](const std::string& archivo) {
    const auto bytes = gsl::make_span(reinterpret_cast<const std::uint8_t*>(archivo.data()), archivo.size());
    const tipos::Reconocido reconocido = tipos::reconocer(bytes);
    return std::make_pair(reconocido, tipos::contrasena_por_cabecera(reconocido.real, bytes));
  };
  const auto plano5 = ver(rar5(false));
  CHECK(plano5.first.real == tipos::Real::rar5);
  CHECK(plano5.first.tipo == protocolo::TipoArchivo::comprimido);
  CHECK(plano5.second == tipos::Contrasena::no);
  const auto cifrado5 = ver(rar5(true));
  CHECK(cifrado5.first.real == tipos::Real::rar5);
  CHECK(cifrado5.second == tipos::Contrasena::si);
  const auto plano4 = ver(rar4(false, false));
  CHECK(plano4.first.real == tipos::Real::rar4);
  CHECK(plano4.first.tipo == protocolo::TipoArchivo::comprimido);
  CHECK(plano4.second == tipos::Contrasena::no);
  const auto cifrado4 = ver(rar4(true, false));
  CHECK(cifrado4.first.real == tipos::Real::rar4);
  CHECK(cifrado4.second == tipos::Contrasena::si);
  const auto cabeceras4 = ver(rar4(false, true));
  CHECK(cabeceras4.first.real == tipos::Real::rar4);
  CHECK(cabeceras4.second == tipos::Contrasena::si);
}

TEST_CASE("RAR5 armado a mano: sin contrasena queda listo y con contrasena la pide") {
  if (!hay_7zip_real()) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Banco b;
  REQUIRE(b.listo);
  const std::wstring plano = b.datos.ruta + L"\\plano.rar";
  const std::wstring cifrado = b.datos.ruta + L"\\cifrado.rar";
  escribir_bytes(plano, rar5(false));
  escribir_bytes(cifrado, rar5(true));
  Corrida c = revisar(b, plano, "clave1", opciones_reales(b), b.entorno());
  CHECK(c.revisado.motivo == Motivo::listo);
  c.revisado.trabado.reset();
  const Corrida d = revisar(b, cifrado, "clave1", opciones_reales(b), b.entorno());
  CHECK(d.revisado.motivo == Motivo::contrasena_equivocada);
  CHECK(corridas(b.temporales.ruta) == 0);
}

namespace {
struct AntivirusContado final : antivirus::Antivirus {
  int estados = 0;
  int analisis = 0;
  std::uint64_t fecha = 1;
  std::vector<antivirus::Problema> problemas{antivirus::Problema::ninguno};

  antivirus::Problema analizar(const std::vector<antivirus::ArchivoAAnalizar>& tanda,
                               std::vector<antivirus::Resultado>& resultados) override {
    ++analisis;
    resultados.assign(tanda.size(), antivirus::Resultado{antivirus::Conclusion::limpio, std::string()});
    const auto indice = static_cast<std::size_t>(analisis - 1);
    return problemas[indice < problemas.size() ? indice : problemas.size() - 1];
  }

  protocolo::EstadoAntivirus estado() override {
    ++estados;
    return protocolo::EstadoAntivirus::listo;
  }

  std::uint64_t fecha_de_la_base_ms() override { return fecha; }
};
}

TEST_CASE("Revisar un comprimido calcula las huellas de ClamAV una sola vez y pide la base solo cuando hace falta") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  {
    AntivirusContado av;
    Corrida c = revisar_con(av, archivo, "clave", b.opciones());
    CHECK(c.revisado.motivo == Motivo::listo);
    CHECK(av.estados == 0);
    CHECK(av.analisis == 1);
    CHECK(c.etapas == std::vector<Etapa>{Etapa::abriendo, Etapa::analizando});
    c.revisado.trabado.reset();
  }
  const auto con_base = [&b](bool consigue, int& pedidas) {
    OpcionesDeComprimido o = b.opciones();
    o.conseguir_base = [consigue, &pedidas]() {
      ++pedidas;
      return consigue;
    };
    return o;
  };
  {
    AntivirusContado av;
    av.fecha = 0;
    int pedidas = 0;
    Corrida c = revisar_con(av, archivo, "clave", con_base(true, pedidas));
    CHECK(c.revisado.motivo == Motivo::listo);
    CHECK(pedidas == 1);
    CHECK(av.estados == 0);
    CHECK(av.analisis == 1);
    CHECK(c.etapas == std::vector<Etapa>{Etapa::bajando_base, Etapa::abriendo, Etapa::analizando});
    c.revisado.trabado.reset();
  }
  {
    AntivirusContado av;
    av.problemas = {antivirus::Problema::base_vencida, antivirus::Problema::ninguno};
    int pedidas = 0;
    Corrida c = revisar_con(av, archivo, "clave", con_base(true, pedidas));
    CHECK(c.revisado.motivo == Motivo::listo);
    CHECK(pedidas == 1);
    CHECK(av.estados == 0);
    CHECK(av.analisis == 2);
    CHECK(c.etapas == std::vector<Etapa>{Etapa::abriendo, Etapa::analizando, Etapa::bajando_base});
    c.revisado.trabado.reset();
  }
  {
    AntivirusContado av;
    av.problemas = {antivirus::Problema::base_vencida, antivirus::Problema::ninguno};
    int pedidas = 0;
    const Corrida c = revisar_con(av, archivo, "clave", con_base(false, pedidas));
    CHECK(c.revisado.motivo == Motivo::sin_base);
    CHECK(pedidas == 1);
    CHECK(av.analisis == 1);
  }
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Sin los programas de ClamAV no se abre el comprimido ni se pide la base") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("lenta\nclave\n");
  OpcionesDeComprimido o = b.opciones();
  int pedidas = 0;
  o.conseguir_base = [&pedidas]() {
    ++pedidas;
    return true;
  };
  o.clamav = antivirus::Programas{b.clam.ruta + L"\\no_esta",
                                  gsl::span<const antivirus::HuellaFija>(b.huellas_clam.data(), b.huellas_clam.size())};
  AntivirusContado av;
  av.fecha = 0;
  const auto inicio = std::chrono::steady_clock::now();
  const Corrida c = revisar_con(av, archivo, "clave", o);
  CHECK(c.revisado.motivo == Motivo::sin_antivirus);
  CHECK(c.etapas.empty());
  CHECK(pedidas == 0);
  CHECK(av.analisis == 0);
  CHECK(std::chrono::steady_clock::now() - inicio < std::chrono::seconds(3));
  o.clamav.carpeta = b.clam.ruta;
  AntivirusContado av2;
  Corrida bien = revisar_con(av2, b.comprimido("bien\nclave\n"), "clave", o);
  CHECK(bien.revisado.motivo == Motivo::listo);
  CHECK(av2.analisis == 1);
  bien.revisado.trabado.reset();
  DeleteFileW((b.clam.ruta + L"\\freshclam.exe").c_str());
  AntivirusContado av3;
  CHECK(revisar_con(av3, b.comprimido("bien\nclave\n"), "clave", o).revisado.motivo == Motivo::sin_antivirus);
  CHECK(av3.analisis == 0);
  CHECK(corridas(b.temporales.ruta) == 0);
}

TEST_CASE("Cancelar mientras se consigue la base da cancelado, no sin base") {
  Banco b;
  REQUIRE(b.listo);
  const std::wstring archivo = b.comprimido("bien\nclave\n");
  {
    std::atomic<bool> cancelar{true};
    AntivirusContado av;
    av.fecha = 0;
    int pedidas = 0;
    OpcionesDeComprimido o = b.opciones();
    o.conseguir_base = [&pedidas]() {
      ++pedidas;
      return true;
    };
    const Corrida c = revisar_con(av, archivo, "clave", o, &cancelar);
    CHECK(c.revisado.motivo == Motivo::cancelado);
    CHECK(pedidas == 0);
    CHECK(c.etapas.empty());
  }
  for (const bool llega : {false, true}) {
    CAPTURE(llega);
    std::atomic<bool> cancelar{false};
    AntivirusContado av;
    av.fecha = 0;
    OpcionesDeComprimido o = b.opciones();
    o.conseguir_base = [&cancelar, llega]() {
      cancelar = true;
      return llega;
    };
    const Corrida c = revisar_con(av, archivo, "clave", o, &cancelar);
    CHECK(c.revisado.motivo == Motivo::cancelado);
    CHECK(av.analisis == 0);
  }
  {
    std::atomic<bool> cancelar{false};
    AntivirusContado av;
    av.problemas = {antivirus::Problema::base_vencida, antivirus::Problema::ninguno};
    OpcionesDeComprimido o = b.opciones();
    o.conseguir_base = [&cancelar]() {
      cancelar = true;
      return false;
    };
    const Corrida c = revisar_con(av, archivo, "clave", o, &cancelar);
    CHECK(c.revisado.motivo == Motivo::cancelado);
    CHECK(av.analisis == 1);
  }
  {
    AntivirusContado av;
    av.fecha = 0;
    OpcionesDeComprimido o = b.opciones();
    o.conseguir_base = []() { return false; };
    CHECK(revisar_con(av, archivo, "clave", o).revisado.motivo == Motivo::sin_base);
  }
  CHECK(corridas(b.temporales.ruta) == 0);
}

}
