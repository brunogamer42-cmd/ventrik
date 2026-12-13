#include "client/cierre.h"
#include "common/archivos.h"
#include <array>
#include <atomic>

namespace ventrik::cliente {
namespace {

std::atomic<HANDLE> g_archivo{INVALID_HANDLE_VALUE};
std::atomic<LPTOP_LEVEL_EXCEPTION_FILTER> g_anterior{nullptr};
std::array<std::uint8_t, kMaximoArchivoDeCierre> g_buffer{};

LONG WINAPI filtro(EXCEPTION_POINTERS* datos) {
  escribir_por_error(datos->ExceptionRecord->ExceptionCode);
  const LPTOP_LEVEL_EXCEPTION_FILTER anterior = g_anterior.load(std::memory_order_relaxed);
  return anterior ? anterior(datos) : EXCEPTION_CONTINUE_SEARCH;
}

}

void escribir_por_error(std::uint32_t codigo) noexcept {
  const HANDLE actual = g_archivo.load(std::memory_order_relaxed);
  if (actual == INVALID_HANDLE_VALUE) {
    return;
  }

  g_buffer[0] = static_cast<std::uint8_t>(kFirmaDeCierre & 0xFFu);
  g_buffer[1] = static_cast<std::uint8_t>((kFirmaDeCierre >> 8) & 0xFFu);
  g_buffer[2] = static_cast<std::uint8_t>((kFirmaDeCierre >> 16) & 0xFFu);
  g_buffer[3] = static_cast<std::uint8_t>((kFirmaDeCierre >> 24) & 0xFFu);
  g_buffer[4] = kFormatoDeCierre;
  g_buffer[5] = static_cast<std::uint8_t>(ComoSeCerro::por_error);
  g_buffer[6] = static_cast<std::uint8_t>(codigo);
  g_buffer[7] = static_cast<std::uint8_t>(codigo >> 8);
  g_buffer[8] = static_cast<std::uint8_t>(codigo >> 16);
  g_buffer[9] = static_cast<std::uint8_t>(codigo >> 24);

  const std::size_t volcados = registro_del_programa().volcar(
      gsl::span<std::uint8_t>(g_buffer.data() + kCabezaDeCierre, g_buffer.size() - kCabezaDeCierre));
  g_buffer[10] = static_cast<std::uint8_t>(volcados / kBytesPorEvento);

  const DWORD total = static_cast<DWORD>(kCabezaDeCierre + volcados);
  DWORD escritos = 0;
  SetFilePointer(actual, 0, nullptr, FILE_BEGIN);
  WriteFile(actual, g_buffer.data(), total, &escritos, nullptr);
  SetEndOfFile(actual);
  FlushFileBuffers(actual);
}

MarcaDeCierre::MarcaDeCierre(const std::wstring& carpeta) {
  cifrado::Secreto contenido;
  if (leer_archivo(carpeta + kArchivoDeCierre, kMaximoArchivoDeCierre, contenido) == LecturaArchivo::leido) {
    anterior_ = leer_marca(contenido.bytes());
  }

  archivo_ = CreateFileW((carpeta + kArchivoDeCierre).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (archivo_ == INVALID_HANDLE_VALUE) {
    return;
  }

  const MarcaLeida cabeza{ComoSeCerro::sin_despedirse, 0, {}};
  const auto bytes = armar_marca(cabeza);
  DWORD escritos = 0;
  WriteFile(archivo_, bytes.data(), static_cast<DWORD>(bytes.size()), &escritos, nullptr);
  FlushFileBuffers(archivo_);

  g_archivo.store(archivo_, std::memory_order_relaxed);
  filtro_anterior_ = SetUnhandledExceptionFilter(filtro);
  g_anterior.store(filtro_anterior_, std::memory_order_relaxed);
}

void MarcaDeCierre::cerrar_bien() {
  if (archivo_ == INVALID_HANDLE_VALUE) {
    return;
  }

  g_archivo.store(INVALID_HANDLE_VALUE, std::memory_order_relaxed);

  const MarcaLeida cabeza{ComoSeCerro::bien, 0, {}};
  const auto bytes = armar_marca(cabeza);
  DWORD escritos = 0;
  SetFilePointer(archivo_, 0, nullptr, FILE_BEGIN);
  WriteFile(archivo_, bytes.data(), static_cast<DWORD>(bytes.size()), &escritos, nullptr);
  SetEndOfFile(archivo_);
  FlushFileBuffers(archivo_);
  CloseHandle(archivo_);
  archivo_ = INVALID_HANDLE_VALUE;

  SetUnhandledExceptionFilter(filtro_anterior_);
  g_anterior.store(filtro_anterior_, std::memory_order_relaxed);
}

MarcaDeCierre::~MarcaDeCierre() {
  cerrar_bien();
}

}
