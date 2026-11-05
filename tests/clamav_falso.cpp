#include <array>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <string>
#include <vector>

#include <windows.h>
#include <sddl.h>
#include <shellapi.h>
#include <wincrypt.h>

#include "junta.h"

namespace {

std::wstring valor_de_argumento(int cantidad, wchar_t** argumentos, const std::wstring& bandera) {
  for (int i = 1; i < cantidad; ++i) {
    const std::wstring actual = argumentos[i];
    if (actual.rfind(bandera, 0) == 0) {
      return actual.substr(bandera.size());
    }
  }
  return std::wstring();
}

std::wstring carpeta_de(const std::wstring& ruta) {
  const std::size_t barra = ruta.find_last_of(L"\\/");
  return barra == std::wstring::npos ? std::wstring() : ruta.substr(0, barra);
}

std::string leer_texto(const std::wstring& ruta) {
  const HANDLE h =
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return std::string();
  }
  std::string texto;
  std::array<char, 4096> bloque{};
  DWORD leidos = 0;
  while (ReadFile(h, bloque.data(), static_cast<DWORD>(bloque.size()), &leidos, nullptr) != 0 && leidos > 0) {
    texto.append(bloque.data(), leidos);
  }
  CloseHandle(h);
  return texto;
}

std::vector<std::string> lineas_de(const std::string& texto) {
  std::vector<std::string> lineas;
  std::size_t inicio = 0;
  while (inicio <= texto.size()) {
    std::size_t fin = texto.find('\n', inicio);
    if (fin == std::string::npos) {
      fin = texto.size();
    }
    std::string linea = texto.substr(inicio, fin - inicio);
    while (!linea.empty() && (linea.back() == '\r' || linea.back() == ' ')) {
      linea.pop_back();
    }
    if (!linea.empty()) {
      lineas.push_back(linea);
    }
    if (fin == texto.size()) {
      break;
    }
    inicio = fin + 1;
  }
  return lineas;
}

std::uint64_t epoca_segundos() {
  FILETIME ft{};
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER u{};
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  const std::uint64_t base = 116444736000000000ull;
  return u.QuadPart >= base ? (u.QuadPart - base) / 10000000ull : 0ull;
}

std::string modo_desde(const std::wstring& carpeta) {
  const std::string texto = leer_texto(carpeta + L"\\ventrik_falso.txt");
  const auto lineas = lineas_de(texto);
  return lineas.empty() ? std::string("limpio") : lineas.front();
}

void escribir_archivo(const std::wstring& ruta, std::size_t bytes, char letra) {
  const HANDLE h = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return;
  }
  const std::string datos(bytes, letra);
  DWORD escritos = 0;
  WriteFile(h, datos.data(), static_cast<DWORD>(datos.size()), &escritos, nullptr);
  CloseHandle(h);
}

int ensuciar(const std::wstring& raiz) {
  const std::wstring solo = raiz + L"\\solo.txt";
  const std::wstring carpeta = raiz + L"\\carpeta_ro";
  escribir_archivo(solo, 4, 's');
  CreateDirectoryW(carpeta.c_str(), nullptr);
  escribir_archivo(carpeta + L"\\adentro.txt", 4, 'a');
  int hechos = CreateHardLinkW((raiz + L"\\enlace.txt").c_str(), solo.c_str(), nullptr) != 0 ? 1 : 0;
  const std::wstring nombre(200, L'h');
  std::wstring hondo[2] = {raiz + L"\\a", raiz + L"\\b"};
  for (std::wstring& camino : hondo) {
    bool bien = CreateDirectoryW(camino.c_str(), nullptr) != 0;
    for (int i = 0; i < 140 && bien; ++i) {
      camino += L"\\" + nombre;
      bien = CreateDirectoryW(camino.c_str(), nullptr) != 0;
    }
    hechos += bien ? 1 : 0;
  }
  const std::wstring fondo = hondo[1] + L"\\fondo.txt";
  escribir_archivo(fondo, 4, 'f');
  for (const std::wstring& ruta : {solo, carpeta + L"\\adentro.txt", carpeta, fondo}) {
    hechos += SetFileAttributesW(ruta.c_str(), FILE_ATTRIBUTE_READONLY) != 0 ? 1 : 0;
  }
  hechos += MoveFileExW((raiz + L"\\b").c_str(), (hondo[0] + L"\\b").c_str(), 0) != 0 ? 1 : 0;
  PSECURITY_DESCRIPTOR leer = nullptr;
  PSECURITY_DESCRIPTOR todo = nullptr;
  PSECURITY_DESCRIPTOR nada = nullptr;
  ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FR;;;WD)", SDDL_REVISION_1, &leer, nullptr);
  ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;WD)", SDDL_REVISION_1, &todo, nullptr);
  ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P", SDDL_REVISION_1, &nada, nullptr);
  SECURITY_ATTRIBUTES con_leer{sizeof(SECURITY_ATTRIBUTES), leer, FALSE};
  SECURITY_ATTRIBUTES con_todo{sizeof(SECURITY_ATTRIBUTES), todo, FALSE};
  const HANDLE protegido = CreateFileW((raiz + L"\\protegido.txt").c_str(), GENERIC_WRITE, 0, &con_leer, CREATE_ALWAYS,
                                       FILE_ATTRIBUTE_READONLY, nullptr);
  if (protegido != INVALID_HANDLE_VALUE) {
    CloseHandle(protegido);
    ++hechos;
  }
  const std::wstring cerrada = raiz + L"\\cerrada";
  CreateDirectoryW(cerrada.c_str(), &con_todo);
  escribir_archivo(cerrada + L"\\adentro.txt", 4, 'c');
  hechos += SetFileSecurityW(cerrada.c_str(), DACL_SECURITY_INFORMATION, nada) != 0 ? 1 : 0;
  for (const PSECURITY_DESCRIPTOR descriptor : {leer, todo, nada}) {
    LocalFree(descriptor);
  }
  return hechos;
}

int como_clamscan(int cantidad, wchar_t** argumentos) {
  const std::wstring lista = valor_de_argumento(cantidad, argumentos, L"--file-list=");
  if (lista.empty()) {
    return 2;
  }
  const std::wstring carpeta = carpeta_de(lista);
  const std::string modo = modo_desde(carpeta);
  const auto rutas = lineas_de(leer_texto(lista));

  wchar_t temporal[MAX_PATH] = {};
  const DWORD largo = GetEnvironmentVariableW(L"TEMP", temporal, MAX_PATH);
  const std::wstring base = largo > 0 && largo < MAX_PATH ? std::wstring(temporal, largo) : std::wstring();
  if (modo == "escribe_afuera") {
    escribir_archivo(carpeta + L"\\intruso.txt", 4, 'x');
  } else if (modo == "deja_basura" && !base.empty()) {
    escribir_archivo(base + L"\\basura.txt", 4, 'b');
    CreateDirectoryW((base + L"\\sub").c_str(), nullptr);
    escribir_archivo(base + L"\\sub\\otra.txt", 4, 'b');
  } else if (modo == "ensucia" && !base.empty()) {
    std::printf("ensucia %d\n", ensuciar(L"\\\\?\\" + base));
  }
  if (modo == "tarda") {
    Sleep(60000);
  } else if (modo == "memoria") {
    std::vector<std::vector<std::uint8_t>> bloques;
    for (;;) {
      bloques.emplace_back(16u * 1024u * 1024u, 0x7Fu);
    }
  } else if (modo == "cae") {
    RaiseException(0xC0000005u, EXCEPTION_NONCONTINUABLE, 0, nullptr);
  } else if (modo == "basura") {
    std::printf("esto no es la salida de clamscan\n@@@@\n");
    return 0;
  }

  bool hubo_virus = false;
  bool hubo_error = false;
  std::uint32_t revisados = 0;
  for (std::size_t i = 0; i < rutas.size(); ++i) {
    const std::string& ruta = rutas[i];
    if (modo == "saltea" && i == 0) {
      continue;
    }
    ++revisados;
    if (modo == "virus" && i == 0) {
      std::printf("%s: Win.Test.Falso-1 FOUND\n", ruta.c_str());
      hubo_virus = true;
    } else if (modo == "error") {
      std::printf("%s: fallo falso ERROR\n", ruta.c_str());
      hubo_error = true;
    } else if (modo == "desaparece") {
      DeleteFileA(ruta.c_str());
      std::printf("%s: Can't open file or directory ERROR\n", ruta.c_str());
      hubo_error = true;
    } else if (modo == "grande") {
      std::printf("%s: Heuristics.Limits.Exceeded.MaxFileSize FOUND\n", ruta.c_str());
    } else if (modo == "encriptado") {
      std::printf("%s: Heuristics.Encrypted.Zip FOUND\n", ruta.c_str());
    } else if (modo == "heuristica_y_virus" && i == 0) {
      std::printf("%s: Heuristics.Encrypted.Zip FOUND\n", ruta.c_str());
      std::printf("%s: Win.Test.Falso-2 FOUND\n", ruta.c_str());
      hubo_virus = true;
    } else {
      std::printf("%s: OK\n", ruta.c_str());
    }
  }

  const std::uint32_t firmas = modo == "firmas_pocas" ? 10u : 5000000u;
  const char* motor = modo == "motor_malo" ? "0.0.0-malo" : "9.9.9-falso";
  std::printf("\n----------- SCAN SUMMARY -----------\n");
  std::printf("Known viruses: %u\n", firmas);
  std::printf("Engine version: %s\n", motor);
  std::printf("Scanned files: %u\n", revisados);
  std::printf("Infected files: 0\n");
  if (hubo_error) {
    return hubo_virus ? 1 : 2;
  }
  return hubo_virus ? 1 : 0;
}

void escribir_archivo(const std::wstring& ruta, const std::string& texto) {
  const HANDLE h =
      CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return;
  }
  DWORD escritos = 0;
  WriteFile(h, texto.data(), static_cast<DWORD>(texto.size()), &escritos, nullptr);
  CloseHandle(h);
}

void escribir_cvd(const std::wstring& ruta) {
  std::string cabecera = "ClamAV-VDB:01 Jan 2026 00-00 +0000:100:5000000:90:00112233445566778899aabbccddeeff:AAAA:falso:" +
                         std::to_string(epoca_segundos());
  cabecera.resize(512, ' ');
  escribir_archivo(ruta, cabecera + std::string(2048, 'x'));
}

int como_freshclam(int cantidad, wchar_t** argumentos) {
  const std::wstring datos = valor_de_argumento(cantidad, argumentos, L"--datadir=");
  if (datos.empty()) {
    return 1;
  }
  const std::string modo = modo_desde(datos);
  if (modo == "fresh_enfriamiento") {
    std::printf("ERROR: failed to download database (error code 429)\n");
    return 1;
  }
  if (modo == "fresh_falla") {
    std::printf("WARNING: aviso\nERROR: no se pudo bajar la base\nERROR: Update failed.\n");
    return 1;
  }
  const std::wstring registro = valor_de_argumento(cantidad, argumentos, L"--log=");
  if (modo == "fresh_vieja" && registro.empty()) {
    std::printf("WARNING: Your ClamAV installation is OUTDATED!\n");
  }
  if (modo == "fresh_vieja" && !registro.empty()) {
    escribir_archivo(registro, "WARNING: Your ClamAV installation is OUTDATED!\n");
  }
  if (modo == "fresh_tarda") {
    Sleep(60000);
  }
  const auto lineas = lineas_de(leer_texto(datos + L"\\ventrik_falso.txt"));
  std::wstring oficial;
  if (lineas.size() >= 2) {
    for (const char c : lineas[1]) {
      oficial.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    }
  }
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    const std::wstring origen = oficial + L"\\" + nombre;
    const std::wstring destino = datos + L"\\" + nombre;
    if (oficial.empty() || GetFileAttributesW(origen.c_str()) == INVALID_FILE_ATTRIBUTES) {
      escribir_cvd(destino);
    } else {
      CopyFileW(origen.c_str(), destino.c_str(), FALSE);
    }
  }
  std::printf("Database test passed.\n");
  std::printf("main.cvd updated\n");
  return 0;
}

int como_escritor(int cantidad, wchar_t** argumentos) {
  for (int i = 1; i < cantidad; ++i) {
    const HANDLE h = CreateFileW(argumentos[i], GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
      std::printf("negado %ls %lu\n", argumentos[i], GetLastError());
      continue;
    }
    DWORD escritos = 0;
    WriteFile(h, "si", 2, &escritos, nullptr);
    CloseHandle(h);
    std::printf("escrito %ls\n", argumentos[i]);
  }
  return 0;
}

int como_certificados() {
  const HCERTSTORE leer = CertOpenStore(CERT_STORE_PROV_SYSTEM_A, 0, 0,
                                        CERT_SYSTEM_STORE_CURRENT_USER | CERT_STORE_READONLY_FLAG, "ROOT");
  std::printf("raices leer %s\n", leer != nullptr ? "si" : "no");
  if (leer != nullptr) {
    CertCloseStore(leer, 0);
  }
  const HCERTSTORE almacen = CertOpenSystemStoreA(0, "ROOT");
  if (almacen == nullptr) {
    std::printf("raices como freshclam no %lu\n", GetLastError());
    return 0;
  }
  CertCloseStore(almacen, 0);
  std::printf("raices como freshclam si\n");
  return 0;
}

int como_escritorio() {
  std::array<wchar_t, 256> nombre{};
  DWORD necesarios = 0;
  GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, nombre.data(),
                            static_cast<DWORD>(sizeof(nombre)), &necesarios);
  std::array<wchar_t, 256> estacion{};
  GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, estacion.data(), static_cast<DWORD>(sizeof(estacion)),
                            &necesarios);
  const HDESK otro = OpenDesktopW(L"Default", 0, FALSE, DESKTOP_JOURNALPLAYBACK | DESKTOP_HOOKCONTROL);
  const HDESK leer = OpenDesktopW(L"Default", 0, FALSE, DESKTOP_READOBJECTS);
  const HDESK propio =
      OpenDesktopW(nombre.data(), 0, FALSE, DESKTOP_SWITCHDESKTOP | DESKTOP_HOOKCONTROL | DESKTOP_JOURNALRECORD);
  const HDESK entrada = OpenInputDesktop(0, FALSE, DESKTOP_JOURNALPLAYBACK);
  INPUT nada{};
  nada.type = INPUT_MOUSE;
  nada.mi.dwFlags = MOUSEEVENTF_MOVE;
  const UINT tecleadas = SendInput(1, &nada, sizeof(nada));
  constexpr int kLado = 64;
  if (leer != nullptr) {
    SetThreadDesktop(leer);
  }
  const HDC pantalla = GetDC(nullptr);
  const HDC memoria = CreateCompatibleDC(pantalla);
  const HBITMAP imagen = CreateCompatibleBitmap(pantalla, kLado, kLado);
  const HGDIOBJ anterior = SelectObject(memoria, imagen);
  const bool copiada = BitBlt(memoria, 0, 0, kLado, kLado, pantalla, 0, 0, SRCCOPY) != 0;
  SelectObject(memoria, anterior);
  BITMAPINFO formato{};
  formato.bmiHeader.biSize = sizeof(formato.bmiHeader);
  formato.bmiHeader.biWidth = kLado;
  formato.bmiHeader.biHeight = -kLado;
  formato.bmiHeader.biPlanes = 1;
  formato.bmiHeader.biBitCount = 32;
  formato.bmiHeader.biCompression = BI_RGB;
  std::vector<std::uint32_t> pixeles(kLado * kLado);
  const bool leida = copiada && GetDIBits(memoria, imagen, 0, kLado, pixeles.data(), &formato, DIB_RGB_COLORS) == kLado;
  int con_algo = 0;
  for (const std::uint32_t p : pixeles) {
    con_algo += (p & 0xFFFFFFu) != 0u ? 1 : 0;
  }
  DeleteObject(imagen);
  DeleteDC(memoria);
  ReleaseDC(nullptr, pantalla);
  std::printf("en %ls\nestacion %ls\ndefault %s\nleer default %s\npropio %s\nentrada %s\nteclear %u\ncaptura %s\n",
              nombre.data(), estacion.data(), otro != nullptr ? "abierto" : "negado", leer != nullptr ? "abierto" : "negado",
              propio != nullptr ? "abierto" : "negado", entrada != nullptr ? "abierto" : "negado", tecleadas,
              leida ? std::to_string(con_algo).c_str() : "negada");
  for (const HDESK d : {otro, leer, propio, entrada}) {
    if (d != nullptr) {
      CloseDesktop(d);
    }
  }
  return 0;
}

void entrada(const char* ruta, const char* tamano, const char* atributos, const char* cifrada) {
  std::printf(
      "Path = %s\nSize = %s\nPacked Size = \nModified = 2026-10-31 00:00:00\nAttributes = %s\nCRC = \nEncrypted = "
      "%s\nMethod = LZMA2:12 7zAES:19\nBlock = 0\n\n",
      ruta, tamano, atributos, cifrada);
}

std::string leer_hasta_salto(bool& hubo_salto) {
  const HANDLE entrada_estandar = GetStdHandle(STD_INPUT_HANDLE);
  std::string leida;
  hubo_salto = false;
  char letra = 0;
  DWORD leidos = 0;
  while (ReadFile(entrada_estandar, &letra, 1, &leidos, nullptr) != 0 && leidos == 1) {
    if (letra == '\n') {
      hubo_salto = true;
      break;
    }
    leida.push_back(letra);
  }
  if (!leida.empty() && leida.back() == '\r') {
    leida.pop_back();
  }
  return leida;
}

int como_7z(int cantidad, wchar_t** argumentos) {
  if (cantidad < 3) {
    return 7;
  }
  const std::wstring comando = argumentos[1];
  const std::wstring comprimido = argumentos[cantidad - 1];
  auto lineas = lineas_de(leer_texto(comprimido));
  const std::string firma_zip = std::string("PK") + static_cast<char>(3) + static_cast<char>(4);
  const std::string firma_7z = std::string("7z") + "\xBC\xAF";
  if (!lineas.empty() && (lineas[0].compare(0, 4, firma_zip) == 0 || lineas[0].compare(0, 4, firma_7z) == 0)) {
    lineas.erase(lineas.begin());
  }
  const std::string modo = lineas.size() > 0 ? lineas[0] : "bien";
  const std::string esperada = lineas.size() > 1 ? lineas[1] : "";
  if (modo == "lenta") {
    Sleep(5000);
  }

  if (!esperada.empty()) {
    std::printf("\nEnter password (will not be echoed):\n");
    std::fflush(stdout);
    bool hubo_salto = false;
    const std::string leida = leer_hasta_salto(hubo_salto);
    if (leida.empty() && !hubo_salto) {
      std::fprintf(stderr, "\nBreak signaled\n");
      return 255;
    }
    if (leida != esperada) {
      std::fprintf(stderr, "ERROR: Wrong password : a.txt\n");
      return 2;
    }
  }

  if (comando == L"l") {
    if (modo == "basura") {
      std::printf("esto no es una lista\n");
      return 0;
    }
    std::printf(
        "\n7-Zip 26.05 (x64) : falso\n\nScanning the drive for archives:\n1 file, 100 bytes (1 KiB)\n\nListing archive: "
        "prueba\n\n--\nPath = prueba\nType = 7z\nPhysical Size = 100\n\n----------\n");
    if (modo == "bomba_lista") {
      entrada("a.txt", "5000000000", "A", "+");
    } else if (modo == "muchos") {
      for (int i = 0; i <= 10000; ++i) {
        const std::string nombre = "f" + std::to_string(i) + ".txt";
        entrada(nombre.c_str(), "1", "A", "+");
      }
    } else {
      const char* cifrada = modo == "sin_cifrar" ? "-" : "+";
      entrada("sub", "0", "D", "-");
      entrada("a.txt", "5", modo == "enlace_lista" ? "AL" : "A", cifrada);
      entrada("sub\\b.txt", "3", "A", cifrada);
    }
    return 0;
  }

  if (comando != L"x") {
    return 7;
  }
  const std::wstring salida = valor_de_argumento(cantidad, argumentos, L"-o");
  if (salida.empty()) {
    return 7;
  }
  CreateDirectoryW(salida.c_str(), nullptr);
  if (modo == "tarda") {
    Sleep(60000);
    return 0;
  }
  if (modo == "pide_si") {
    std::printf(
        "Would you like to replace the existing file:\n  Path:     a.txt\n? (Y)es / (N)o / (A)lways / (S)kip all / "
        "A(u)to rename all / (Q)uit? ");
    std::fflush(stdout);
    bool hubo_salto = false;
    leer_hasta_salto(hubo_salto);
    std::fprintf(stderr, "\nBreak signaled\n");
    return 255;
  }
  const std::wstring sub = salida + L"\\sub";
  CreateDirectoryW(sub.c_str(), nullptr);
  escribir_archivo(salida + L"\\a.txt", modo == "miente" ? 50 : 5, 'a');
  if (modo == "enlace_duro") {
    CreateHardLinkW((sub + L"\\b.txt").c_str(), (salida + L"\\a.txt").c_str(), nullptr);
  } else if (modo != "falta") {
    escribir_archivo(sub + L"\\b.txt", 3, 'b');
  }
  if (modo == "sobra") {
    escribir_archivo(salida + L"\\c.txt", 1, 'c');
  }
  if (modo == "union") {
    hacer_union(salida + L"\\junta", sub);
  }
  if (modo == "llena") {
    Sleep(3000);
  }
  std::printf("Everything is Ok\n");
  return 0;
}

}

int main() {
  int cantidad = 0;
  wchar_t** argumentos = CommandLineToArgvW(GetCommandLineW(), &cantidad);
  if (argumentos == nullptr || cantidad < 1) {
    return 1;
  }
  std::wstring exe = argumentos[0];
  for (auto& c : exe) {
    c = static_cast<wchar_t>(towlower(c));
  }
  const int codigo = exe.find(L"certificados") != std::wstring::npos ? como_certificados()
                     : exe.find(L"escritorio") != std::wstring::npos  ? como_escritorio()
                     : exe.find(L"escritor") != std::wstring::npos  ? como_escritor(cantidad, argumentos)
                     : exe.find(L"freshclam") != std::wstring::npos ? como_freshclam(cantidad, argumentos)
                     : exe.find(L"7z") != std::wstring::npos        ? como_7z(cantidad, argumentos)
                                                                    : como_clamscan(cantidad, argumentos);
  LocalFree(argumentos);
  return codigo;
}
