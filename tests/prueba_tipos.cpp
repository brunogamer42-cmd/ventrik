#include <cstdint>
#include <string>
#include <vector>

#include "common/tipos_de_archivo.h"
#include <doctest/doctest.h>

using ventrik::protocolo::TipoArchivo;
using ventrik::tipos::Contrasena;
using ventrik::tipos::Real;

namespace {
std::vector<std::uint8_t> bytes(const std::string& texto) {
  std::vector<std::uint8_t> resultado(texto.size());
  for (std::size_t i = 0; i < texto.size(); ++i) {
    resultado[i] = static_cast<std::uint8_t>(texto[i]);
  }
  return resultado;
}

void poner_u16(std::vector<std::uint8_t>& destino, std::uint16_t valor) {
  destino.push_back(static_cast<std::uint8_t>(valor & 0xFF));
  destino.push_back(static_cast<std::uint8_t>(valor >> 8));
}

void poner_u32(std::vector<std::uint8_t>& destino, std::uint32_t valor) {
  for (int i = 0; i < 4; ++i) {
    destino.push_back(static_cast<std::uint8_t>((valor >> (8 * i)) & 0xFF));
  }
}

std::vector<std::uint8_t> cabecera_zip(std::uint16_t banderas, const std::string& nombre, std::uint32_t comprimido) {
  std::vector<std::uint8_t> resultado = bytes("PK\x03\x04");
  poner_u16(resultado, 20);
  poner_u16(resultado, banderas);
  poner_u16(resultado, 0);
  poner_u16(resultado, 0);
  poner_u16(resultado, 0);
  poner_u32(resultado, 0);
  poner_u32(resultado, comprimido);
  poner_u32(resultado, comprimido);
  poner_u16(resultado, static_cast<std::uint16_t>(nombre.size()));
  poner_u16(resultado, 0);
  resultado.insert(resultado.end(), nombre.begin(), nombre.end());
  resultado.insert(resultado.end(), comprimido, static_cast<std::uint8_t>('x'));
  return resultado;
}

std::vector<std::uint8_t> juntar(std::vector<std::uint8_t> primero, const std::vector<std::uint8_t>& segundo) {
  primero.insert(primero.end(), segundo.begin(), segundo.end());
  return primero;
}

void reconoce(const std::vector<std::uint8_t>& cabecera, Real real, TipoArchivo tipo) {
  const auto resultado = ventrik::tipos::reconocer(cabecera);
  CHECK(resultado.real == real);
  CHECK(resultado.tipo == tipo);
}

Contrasena contrasena(Real real, const std::vector<std::uint8_t>& cabecera) {
  return ventrik::tipos::contrasena_por_cabecera(real, cabecera);
}
}

TEST_CASE("Reconoce los tipos por la cabecera") {
  reconoce(bytes(std::string("MZ\x90\x00", 4)), Real::programa, TipoArchivo::programa);
  reconoce(cabecera_zip(0, "a.txt", 1), Real::zip, TipoArchivo::comprimido);
  reconoce(bytes(std::string("Rar!\x1A\x07\x00", 7)), Real::rar4, TipoArchivo::comprimido);
  reconoce(bytes(std::string("Rar!\x1A\x07\x01\x00", 8)), Real::rar5, TipoArchivo::comprimido);
  reconoce({0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C}, Real::siete_z, TipoArchivo::comprimido);
  reconoce(bytes("%PDF-1.7"), Real::pdf, TipoArchivo::documento);
  reconoce({0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}, Real::png, TipoArchivo::imagen);
  reconoce({0xFF, 0xD8, 0xFF, 0xE0}, Real::jpeg, TipoArchivo::imagen);
  reconoce(bytes("GIF89a"), Real::gif, TipoArchivo::imagen);
  reconoce(bytes(std::string("RIFF\x00\x00\x00\x00" "WEBP", 12)), Real::webp, TipoArchivo::imagen);
  reconoce(bytes(std::string("RIFF\x00\x00\x00\x00" "WAVE", 12)), Real::wav, TipoArchivo::audio);
  reconoce(bytes(std::string("RIFF\x00\x00\x00\x00" "AVI ", 12)), Real::avi, TipoArchivo::video);
  reconoce(juntar(bytes("BM"), std::vector<std::uint8_t>(12, 0)), Real::bmp, TipoArchivo::imagen);
  reconoce(bytes("OggS"), Real::ogg, TipoArchivo::audio);
  reconoce(bytes("fLaC"), Real::flac, TipoArchivo::audio);
  reconoce({'I', 'D', '3', 0x04}, Real::mp3, TipoArchivo::audio);
  reconoce({0xFF, 0xFB, 0x90, 0x00}, Real::mp3, TipoArchivo::audio);
  reconoce({0x00, 0x00, 0x00, 0x18, 'f', 't', 'y', 'p', 'm', 'p', '4', '2'}, Real::mp4, TipoArchivo::video);
  reconoce({0x1A, 0x45, 0xDF, 0xA3}, Real::matroska, TipoArchivo::video);
  reconoce({0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1}, Real::ole, TipoArchivo::documento);
  reconoce(bytes("hola mundo\r\n"), Real::texto, TipoArchivo::texto);
  reconoce({'a', 0x00, 'b'}, Real::desconocido, TipoArchivo::otro);
  reconoce({}, Real::desconocido, TipoArchivo::otro);
}

TEST_CASE("El texto cortado a los 4096 bytes sigue siendo texto") {
  std::vector<std::uint8_t> cabecera(4095, 'a');
  cabecera.push_back(0xC3);
  REQUIRE(cabecera.size() == ventrik::tipos::kBytesParaReconocer);
  reconoce(cabecera, Real::texto, TipoArchivo::texto);
  std::vector<std::uint8_t> corta(100, 'a');
  corta.push_back(0xC3);
  reconoce(corta, Real::desconocido, TipoArchivo::otro);
}

TEST_CASE("es_comprimido") {
  CHECK(ventrik::tipos::es_comprimido(Real::zip));
  CHECK(ventrik::tipos::es_comprimido(Real::rar4));
  CHECK(ventrik::tipos::es_comprimido(Real::rar5));
  CHECK(ventrik::tipos::es_comprimido(Real::siete_z));
  CHECK_FALSE(ventrik::tipos::es_comprimido(Real::pdf));
  CHECK_FALSE(ventrik::tipos::es_comprimido(Real::programa));
  CHECK_FALSE(ventrik::tipos::es_comprimido(Real::texto));
}

TEST_CASE("Comprimidos con contraseña por la cabecera") {
  CHECK(contrasena(Real::zip, cabecera_zip(0, "a.txt", 3)) == Contrasena::no);
  CHECK(contrasena(Real::zip, cabecera_zip(1, "a.txt", 3)) == Contrasena::si);
  CHECK(contrasena(Real::zip, juntar(cabecera_zip(0, "a.txt", 3), cabecera_zip(1, "b.txt", 3))) == Contrasena::si);
  CHECK(contrasena(Real::zip, juntar(cabecera_zip(8, "a.txt", 0), cabecera_zip(1, "b.txt", 0))) == Contrasena::no);
  const std::vector<std::uint8_t> rar4 = bytes(std::string("Rar!\x1A\x07\x00", 7));
  CHECK(contrasena(Real::rar4, juntar(rar4, {0x00, 0x00, 0x73, 0x80, 0x00, 0x0D, 0x00, 0, 0, 0, 0, 0, 0})) ==
        Contrasena::si);
  const std::vector<std::uint8_t> principal = {0x00, 0x00, 0x73, 0x00, 0x00, 0x0D, 0x00, 0, 0, 0, 0, 0, 0};
  CHECK(contrasena(Real::rar4, juntar(juntar(rar4, principal), {0x00, 0x00, 0x74, 0x04, 0x00, 0x20, 0x00})) ==
        Contrasena::si);
  CHECK(contrasena(Real::rar4, juntar(juntar(rar4, principal), {0x00, 0x00, 0x74, 0x00, 0x00, 0x20, 0x00})) ==
        Contrasena::no);
  const std::vector<std::uint8_t> rar5 = {0x52, 0x61, 0x72, 0x21, 0x1A, 0x07, 0x01, 0x00};
  CHECK(contrasena(Real::rar5, juntar(rar5, {0x00, 0x00, 0x00, 0x00, 0x02, 0x04, 0x00})) == Contrasena::si);
  CHECK(contrasena(Real::rar5, juntar(rar5, {0x00, 0x00, 0x00, 0x00, 0x05, 0x02, 0x01, 0x02, 0x01, 0x01})) ==
        Contrasena::si);
  CHECK(contrasena(Real::rar5, juntar(rar5, {0x00, 0x00, 0x00, 0x00, 0x03, 0x01, 0x00, 0x00})) == Contrasena::no);
  CHECK(contrasena(Real::rar5, juntar(rar5, {0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF})) == Contrasena::no);
  CHECK(contrasena(Real::siete_z, {0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C}) == Contrasena::no_se_sabe);
  CHECK(contrasena(Real::png, {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}) == Contrasena::no);
}

TEST_CASE("Nombres de archivo válidos") {
  for (const std::string& nombre :
       {std::string("foto.jpg"), std::string("Informe final.pdf"), std::string("\xC3\xB1" "and" "\xC3\xBA" ".txt"),
        std::string(".bashrc"), std::string("com"), std::string("com10.txt"), std::string("console.txt"),
        std::string("lpt.txt"), std::string("a.b.c"), std::string(255, 'a')}) {
    CAPTURE(nombre);
    CHECK(ventrik::tipos::es_nombre_de_archivo_valido(nombre));
  }
}

TEST_CASE("Nombres de archivo con trampas") {
  for (const std::string& nombre :
       {std::string(), std::string(256, 'a'), std::string(513, 'a'), std::string("a/b"), std::string("a\\b"),
        std::string("a:b"), std::string("a*b"), std::string("a?b"), std::string("a\"b"), std::string("a<b"),
        std::string("a>b"), std::string("a|b"), std::string("fin."), std::string("fin "), std::string("dos  espacios"),
        std::string("."), std::string(".."), std::string("CON"), std::string("con.txt"), std::string("Con .txt"),
        std::string("nul"), std::string("COM1.log"), std::string("lpt9"), std::string("COM" "\xC2\xB9" ".txt"),
        std::string("LPT" "\xC2\xB3"), std::string("conin$"), std::string("CONOUT$.x"), std::string("a\tb"),
        std::string("a\0b", 3), std::string("a" "\xE2\x80\xAE" "b"), std::string("a" "\xE2\x80\x8B" "b"),
        std::string("a" "\xC2\x85" "b"), std::string("\xC3\x28")}) {
    CAPTURE(nombre);
    CHECK_FALSE(ventrik::tipos::es_nombre_de_archivo_valido(nombre));
  }
}

TEST_CASE("La extensión final") {
  CHECK(ventrik::tipos::extension_final("Foto.JPG") == "jpg");
  CHECK(ventrik::tipos::extension_final("a.tar.gz") == "gz");
  CHECK(ventrik::tipos::extension_final(".bashrc") == "bashrc");
  CHECK(ventrik::tipos::extension_final("sin").empty());
  CHECK(ventrik::tipos::extension_final("fin.").empty());
}

TEST_CASE("Tipos que no se aceptan") {
  for (const char* nombre : {"acceso.LNK", "x.url", "y.pif", "z.scf", "b.library-ms", "c.searchconnector-ms",
                             "desktop.ini", "Desktop.INI", "autorun.inf", "thumbs.db", "folder.htt"}) {
    CAPTURE(nombre);
    CHECK(ventrik::tipos::es_tipo_prohibido(nombre));
  }
  CHECK_FALSE(ventrik::tipos::es_tipo_prohibido("foto.jpg"));
  CHECK_FALSE(ventrik::tipos::es_tipo_prohibido("desktop.txt"));
  CHECK_FALSE(ventrik::tipos::es_tipo_prohibido("lnk"));
}

TEST_CASE("Archivos peligrosos") {
  for (const char* nombre :
       {"a.exe", "a.EXE", "b.js", "c.ps1", "d.iso", "e.html", "f.scr", "g.bat", "h.msi", "i.dll", "j.lnk", "k.library-ms",
        "escritorio.rdp", "consulta.iqy", "planilla.slk", "app.appinstaller", "parche.msu", "notas.one", "notas.onepkg",
        "raiz.cer", "busqueda.search-ms", "atajo.xnk", "programa.pyzw"}) {
    CAPTURE(nombre);
    CHECK(ventrik::tipos::es_peligroso(nombre));
  }
  for (const char* nombre : {"foto.jpg", "tema.mp3", "sin_extension", "documento.pdf", "nota.txt"}) {
    CAPTURE(nombre);
    CHECK_FALSE(ventrik::tipos::es_peligroso(nombre));
  }
}

TEST_CASE("Lo que se puede bajar solo") {
  CHECK(ventrik::tipos::se_puede_bajar_solo("foto.JPG"));
  CHECK(ventrik::tipos::se_puede_bajar_solo("musica.mp3"));
  CHECK(ventrik::tipos::se_puede_bajar_solo("nota.txt"));
  CHECK(ventrik::tipos::se_puede_bajar_solo("video.mkv"));
  CHECK_FALSE(ventrik::tipos::se_puede_bajar_solo("a.exe"));
  CHECK_FALSE(ventrik::tipos::se_puede_bajar_solo("doc.pdf"));
  CHECK_FALSE(ventrik::tipos::se_puede_bajar_solo("sin"));
  CHECK_FALSE(ventrik::tipos::se_puede_bajar_solo("pagina.html"));
}

TEST_CASE("El programa disfrazado recibe su extensión") {
  CHECK(ventrik::tipos::con_extension_real("foto.jpg", Real::programa) == "foto.jpg.exe");
  CHECK(ventrik::tipos::con_extension_real("app.exe", Real::programa) == "app.exe");
  CHECK(ventrik::tipos::con_extension_real("app.SCR", Real::programa) == "app.SCR");
  CHECK(ventrik::tipos::con_extension_real("foto.jpg", Real::jpeg) == "foto.jpg");
  const std::string largo = ventrik::tipos::con_extension_real(std::string(253, 'a'), Real::programa);
  CHECK(largo.substr(largo.size() - 4) == ".exe");
  CHECK(largo.size() <= 255);
  CHECK(ventrik::tipos::es_nombre_de_archivo_valido(largo));
  const std::string raro = ventrik::tipos::con_extension_real(std::string(250, 'a') + "  .", Real::programa);
  CHECK(raro.substr(raro.size() - 4) == ".exe");
  CHECK(raro.find(". exe") == std::string::npos);
  CHECK(raro.find(" .exe") == std::string::npos);
}

TEST_CASE("Acortar un nombre por el medio") {
  CHECK(ventrik::tipos::acortar_nombre(L"abc", 10) == L"abc");
  const std::wstring corto = ventrik::tipos::acortar_nombre(L"nombre_muy_largo_de_archivo.txt", 12);
  CHECK(corto.size() == 12);
  CHECK(corto.substr(corto.size() - 4) == L".txt");
  CHECK(corto.find(static_cast<wchar_t>(0x2026)) != std::wstring::npos);
  CHECK(corto.substr(0, 3) == L"nom");
  CHECK(ventrik::tipos::acortar_nombre(L"sinextensionlarguisima", 8).size() == 8);
  CHECK(ventrik::tipos::acortar_nombre(L"x.txt", 0).empty());
  std::wstring caritas;
  for (int i = 0; i < 40; ++i) {
    caritas.push_back(static_cast<wchar_t>(0xD83D));
    caritas.push_back(static_cast<wchar_t>(0xDE00));
  }
  caritas += L".png";
  const std::wstring acortado = ventrik::tipos::acortar_nombre(caritas, 11);
  CHECK(acortado.substr(acortado.size() - 4) == L".png");
  CHECK(acortado.size() <= 11);
  for (std::size_t i = 0; i < acortado.size(); ++i) {
    if (acortado[i] == static_cast<wchar_t>(0xD83D)) {
      REQUIRE(i + 1 < acortado.size());
      CHECK(acortado[i + 1] == static_cast<wchar_t>(0xDE00));
    }
    if (acortado[i] == static_cast<wchar_t>(0xDE00)) {
      REQUIRE(i > 0);
      CHECK(acortado[i - 1] == static_cast<wchar_t>(0xD83D));
    }
  }
}
