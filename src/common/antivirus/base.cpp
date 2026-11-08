#include "common/antivirus/antivirus.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct IUnknown;

#include <windows.h>

#include <mbedtls/md5.h>

#include "common/antivirus/caja.h"
#include "common/archivos.h"

namespace ventrik::antivirus {
namespace {

std::optional<std::uint64_t> tamano_de(const std::wstring& ruta, HANDLE& fuera) {
  const HANDLE h =
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }
  LARGE_INTEGER tamano{};
  if (GetFileSizeEx(h, &tamano) == 0 || tamano.QuadPart < 0) {
    CloseHandle(h);
    return std::nullopt;
  }
  fuera = h;
  return static_cast<std::uint64_t>(tamano.QuadPart);
}

bool reemplazar_archivo(const std::wstring& parte, const std::wstring& ruta) {
  if (MoveFileExW(parte.c_str(), ruta.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
    return true;
  }
  const std::wstring vieja = ruta + L".vieja";
  if (MoveFileExW(ruta.c_str(), vieja.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
    return false;
  }
  if (MoveFileExW(parte.c_str(), ruta.c_str(), MOVEFILE_WRITE_THROUGH) == 0) {
    MoveFileExW(vieja.c_str(), ruta.c_str(), MOVEFILE_WRITE_THROUGH);
    return false;
  }
  DeleteFileW(vieja.c_str());
  return true;
}

}

Problema trabar_base(const std::wstring& carpeta_base, std::uint64_t ahora_ms, Trabados& trabados,
                     std::uint64_t& fecha_ms) {
  fecha_ms = 0;
  if (carpeta_base.empty()) {
    return Problema::sin_base;
  }
  permitir_lectura_a_los_paquetes(carpeta_base);
  const std::uint64_t ahora_s = ahora_ms / 1000ull;
  std::uint64_t mas_nueva_s = 0;
  bool hubo = false;
  const protocolo::BaseDeVirus bases[] = {protocolo::BaseDeVirus::principal, protocolo::BaseDeVirus::diaria,
                                          protocolo::BaseDeVirus::bytecode};
  for (const auto cual : bases) {
    const wchar_t* nombre = nombre_de_base(cual);
    if (nombre == nullptr) {
      return Problema::sin_base;
    }
    const std::wstring ruta = carpeta_base + L"\\" + nombre;
    HANDLE h = INVALID_HANDLE_VALUE;
    const auto tam = tamano_de(ruta, h);
    if (!tam) {
      return Problema::sin_base;
    }
    trabados.push_back(Manija(h));
    const auto cab = leer_cabecera_de_archivo(ruta);
    if (!cab) {
      return Problema::sin_base;
    }
    if (!hubo || cab->fecha_s > mas_nueva_s) {
      mas_nueva_s = cab->fecha_s;
      hubo = true;
    }
  }
  if (!hubo) {
    return Problema::sin_base;
  }
  fecha_ms = mas_nueva_s * 1000ull;
  if (ahora_s > mas_nueva_s && (ahora_s - mas_nueva_s) / 86400ull >= kDiasBaseVencida) {
    return Problema::base_vencida;
  }
  return Problema::ninguno;
}

std::optional<ArchivoDeBase> base_para_dar(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                                           std::uint32_t version_que_tengo) {
  const wchar_t* nombre = nombre_de_base(cual);
  if (nombre == nullptr) {
    return std::nullopt;
  }
  const std::wstring ruta = carpeta_base + L"\\" + nombre;
  HANDLE h = INVALID_HANDLE_VALUE;
  const auto tam = tamano_de(ruta, h);
  if (!tam) {
    return std::nullopt;
  }
  CloseHandle(h);
  if (*tam == 0 || *tam > kMaximoBytesBase) {
    return std::nullopt;
  }
  const auto cab = leer_cabecera_de_archivo(ruta);
  if (!cab) {
    return std::nullopt;
  }
  if (cab->version <= version_que_tengo) {
    return std::nullopt;
  }
  ArchivoDeBase archivo;
  archivo.ruta = ruta;
  archivo.tamano = *tam;
  archivo.cabecera = *cab;
  return archivo;
}

std::optional<CabeceraCvd> verificar_cvd_de_archivo(const std::wstring& ruta, protocolo::BaseDeVirus cual,
                                                    const std::function<bool()>& cortar) {
  const HANDLE h =
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }
  const Manija archivo(h);
  LARGE_INTEGER tamano{};
  if (GetFileSizeEx(archivo.get(), &tamano) == 0 || tamano.QuadPart <= static_cast<LONGLONG>(kBytesCabeceraCvd) ||
      static_cast<std::uint64_t>(tamano.QuadPart) > kMaximoBytesBase) {
    return std::nullopt;
  }
  const std::uint64_t largo_del_resto = static_cast<std::uint64_t>(tamano.QuadPart) - kBytesCabeceraCvd;
  std::array<std::uint8_t, kBytesCabeceraCvd> bytes_de_cabecera{};
  DWORD leidos = 0;
  if (ReadFile(archivo.get(), bytes_de_cabecera.data(), static_cast<DWORD>(bytes_de_cabecera.size()), &leidos,
               nullptr) == 0 ||
      leidos != static_cast<DWORD>(bytes_de_cabecera.size())) {
    return std::nullopt;
  }
  const auto cabecera = leer_cabecera_cvd(bytes_de_cabecera);
  if (!cabecera) {
    return std::nullopt;
  }
  mbedtls_md5_context contexto;
  mbedtls_md5_init(&contexto);
  const auto liberar = gsl::finally([&contexto] { mbedtls_md5_free(&contexto); });
  if (mbedtls_md5_starts(&contexto) != 0) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> bloque(kBytesParaBuscarLaBase);
  std::vector<std::uint8_t> inicio;
  std::uint64_t leidos_total = 0;
  for (;;) {
    if ((cortar && cortar()) ||
        ReadFile(archivo.get(), bloque.data(), static_cast<DWORD>(bloque.size()), &leidos, nullptr) == 0) {
      return std::nullopt;
    }
    if (leidos == 0) {
      break;
    }
    leidos_total += leidos;
    if (leidos_total > largo_del_resto || mbedtls_md5_update(&contexto, bloque.data(), leidos) != 0) {
      return std::nullopt;
    }
    const std::size_t tomar = std::min<std::size_t>(leidos, kBytesParaBuscarLaBase - inicio.size());
    inicio.insert(inicio.end(), bloque.begin(), bloque.begin() + static_cast<std::ptrdiff_t>(tomar));
  }
  std::array<std::uint8_t, 16> md5{};
  if (leidos_total != largo_del_resto || mbedtls_md5_finish(&contexto, md5.data()) != 0 ||
      !cvd_es_oficial(*cabecera, md5, inicio, cual)) {
    return std::nullopt;
  }
  return cabecera;
}

bool instalar_base(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                   gsl::span<const std::uint8_t> contenido, std::uint64_t ahora_ms,
                   const std::function<bool()>& cortar) {
  const auto cortado = [&cortar] { return cortar && cortar(); };
  const wchar_t* nombre = nombre_de_base(cual);
  if (nombre == nullptr || cortado()) {
    return false;
  }
  const auto nueva = verificar_cvd(contenido, cual);
  if (!nueva) {
    return false;
  }
  const std::wstring ruta = carpeta_base + L"\\" + nombre;
  const auto instalada = verificar_cvd_de_archivo(ruta, cual, cortar);
  if (cortado() || !se_puede_instalar(*nueva, instalada, cual, ahora_ms / 1000ull)) {
    return false;
  }
  if (instalada && instalada->md5 == nueva->md5) {
    return true;
  }
  if (!crear_carpetas(carpeta_base)) {
    return false;
  }
  const std::wstring parte = ruta + L".parte";
  if (!escribir_archivo_completo(parte, contenido, cortar)) {
    return false;
  }
  if (!reemplazar_archivo(parte, ruta)) {
    DeleteFileW(parte.c_str());
    return false;
  }
  return true;
}

CandadoDeLaBase::CandadoDeLaBase(std::chrono::milliseconds espera, const std::function<bool()>& cortar) {
  HANDLE m = CreateMutexW(nullptr, FALSE, L"Global\\VentrikClamAVBase");
  if (m == nullptr) {
    m = CreateMutexW(nullptr, FALSE, L"VentrikClamAVBase");
  }
  mutex_ = m;
  if (m == nullptr) {
    return;
  }
  const std::uint64_t total = static_cast<std::uint64_t>(std::max<long long>(0, espera.count()));
  const DWORD inicio = GetTickCount();
  const std::uint64_t pedazo = cortar ? 250ull : 0xFFFFFFFEull;
  for (;;) {
    const std::uint64_t pasado = static_cast<std::uint64_t>(static_cast<DWORD>(GetTickCount() - inicio));
    const std::uint64_t falta = pasado >= total ? 0 : total - pasado;
    const DWORD r = WaitForSingleObject(m, static_cast<DWORD>(std::min(falta, pedazo)));
    if (r == WAIT_OBJECT_0 || r == WAIT_ABANDONED) {
      tomado_ = true;
      return;
    }
    if (r != WAIT_TIMEOUT || falta == 0) {
      return;
    }
    if (cortar && cortar()) {
      return;
    }
  }
}

CandadoDeLaBase::~CandadoDeLaBase() {
  if (tomado_ && mutex_ != nullptr) {
    ReleaseMutex(static_cast<HANDLE>(mutex_));
  }
  if (mutex_ != nullptr) {
    CloseHandle(static_cast<HANDLE>(mutex_));
  }
}

bool CandadoDeLaBase::tomado() const { return tomado_; }

}
