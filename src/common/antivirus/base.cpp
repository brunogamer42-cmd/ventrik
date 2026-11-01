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
  const std::uint64_t ahora_s = ahora_ms / 1000ull;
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

bool instalar_base(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                   gsl::span<const std::uint8_t> contenido, std::uint64_t ahora_ms) {
  const wchar_t* nombre = nombre_de_base(cual);
  if (nombre == nullptr || contenido.size() < kBytesCabeceraCvd || contenido.size() > kMaximoBytesBase) {
    return false;
  }
  const auto nueva = leer_cabecera_cvd(gsl::span<const std::uint8_t>(contenido.data(), kBytesCabeceraCvd));
  if (!nueva) {
    return false;
  }
  const std::uint64_t ahora_s = ahora_ms / 1000ull;
  if (ahora_s > nueva->fecha_s && (ahora_s - nueva->fecha_s) / 86400ull >= kDiasBaseVencida) {
    return false;
  }
  const std::wstring ruta = carpeta_base + L"\\" + nombre;
  const auto vieja = leer_cabecera_de_archivo(ruta);
  if (vieja && nueva->version < vieja->version) {
    return false;
  }
  if (!crear_carpetas(carpeta_base)) {
    return false;
  }
  const std::wstring parte = ruta + L".parte";
  if (!escribir_archivo_completo(parte, contenido)) {
    return false;
  }
  if (!reemplazar_archivo(parte, ruta)) {
    DeleteFileW(parte.c_str());
    return false;
  }
  return true;
}

CandadoDeLaBase::CandadoDeLaBase(std::chrono::milliseconds espera) {
  HANDLE m = CreateMutexW(nullptr, FALSE, L"Global\\VentrikClamAVBase");
  if (m == nullptr) {
    m = CreateMutexW(nullptr, FALSE, L"VentrikClamAVBase");
  }
  mutex_ = m;
  if (m == nullptr) {
    return;
  }
  const DWORD ms = static_cast<DWORD>(std::max<long long>(0, espera.count()));
  const DWORD r = WaitForSingleObject(m, ms);
  tomado_ = (r == WAIT_OBJECT_0 || r == WAIT_ABANDONED);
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
