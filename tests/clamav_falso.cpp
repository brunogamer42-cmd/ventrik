#include <array>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <string>
#include <vector>

#include <windows.h>
#include <shellapi.h>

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

int como_clamscan(int cantidad, wchar_t** argumentos) {
  const std::wstring lista = valor_de_argumento(cantidad, argumentos, L"--file-list=");
  if (lista.empty()) {
    return 2;
  }
  const std::wstring carpeta = carpeta_de(lista);
  const std::string modo = modo_desde(carpeta);
  const auto rutas = lineas_de(leer_texto(lista));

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

void escribir_cvd(const std::wstring& ruta) {
  std::string cabecera = "ClamAV-VDB:01 Jan 2026 00-00 +0000:100:5000000:90:00112233445566778899aabbccddeeff:AAAA:falso:" +
                         std::to_string(epoca_segundos());
  cabecera.resize(512, ' ');
  std::string cuerpo(2048, 'x');
  const HANDLE h =
      CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return;
  }
  DWORD escritos = 0;
  WriteFile(h, cabecera.data(), static_cast<DWORD>(cabecera.size()), &escritos, nullptr);
  WriteFile(h, cuerpo.data(), static_cast<DWORD>(cuerpo.size()), &escritos, nullptr);
  CloseHandle(h);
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
    std::printf("ERROR: no se pudo bajar la base\n");
    return 1;
  }
  escribir_cvd(datos + L"\\main.cvd");
  escribir_cvd(datos + L"\\daily.cvd");
  escribir_cvd(datos + L"\\bytecode.cvd");
  std::printf("Database test passed.\n");
  std::printf("main.cvd updated\n");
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
  const int codigo =
      exe.find(L"freshclam") != std::wstring::npos ? como_freshclam(cantidad, argumentos) : como_clamscan(cantidad, argumentos);
  LocalFree(argumentos);
  return codigo;
}
