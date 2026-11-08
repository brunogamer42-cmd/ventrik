#include "client/descargas.h"

#include <string>
#include <system_error>
#include <thread>

struct IUnknown;

#if _WIN32_WINNT < 0x0600
#undef _WIN32_IE
#define _WIN32_IE 0x0603
#endif

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include "client/guardados.h"
#include "common/tipos_de_archivo.h"
#include "common/utf.h"

#ifndef SEE_MASK_NOASYNC
#define SEE_MASK_NOASYNC 0x00000100
#endif

namespace ventrik::cliente {
namespace {
class ConCom {
 public:
  ConCom() : bien_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {}
  ~ConCom() {
    if (bien_) {
      CoUninitialize();
    }
  }
  ConCom(const ConCom&) = delete;
  ConCom& operator=(const ConCom&) = delete;

 private:
  bool bien_ = false;
};
}

bool en_otro_hilo_con_com(std::function<void()> tarea) {
  if (!tarea) {
    return false;
  }
  try {
    std::thread hilo([tarea = std::move(tarea)]() {
      SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
      const ConCom com;
      tarea();
    });
    hilo.detach();
    return true;
  } catch (const std::system_error&) {
    return false;
  }
}

std::wstring carpeta_de_descargas_de_fabrica(std::wstring_view nombre_en_xp) {
  const HMODULE shell = GetModuleHandleW(L"shell32.dll");
  if (shell != nullptr) {
    using Funcion = HRESULT(WINAPI*)(const GUID&, DWORD, HANDLE, PWSTR*);
    const auto conocida = reinterpret_cast<Funcion>(GetProcAddress(shell, "SHGetKnownFolderPath"));
    if (conocida != nullptr) {
      const GUID descargas = {0x374DE290, 0x123F, 0x4565, {0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B}};
      PWSTR ruta = nullptr;
      const HRESULT hr = conocida(descargas, 0, nullptr, &ruta);
      if (SUCCEEDED(hr) && ruta != nullptr) {
        std::wstring resultado(ruta);
        CoTaskMemFree(ruta);
        return resultado + L"\\Ventrik";
      }
      if (ruta != nullptr) {
        CoTaskMemFree(ruta);
      }
    }
  }
  wchar_t carpeta[MAX_PATH] = {};
  if (SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, carpeta) == S_OK) {
    return std::wstring(carpeta) + L"\\" + std::wstring(nombre_en_xp);
  }
  return std::wstring();
}

std::optional<std::wstring> ruta_para_guardar(const std::wstring& carpeta, std::string_view nombre,
                                              const std::function<bool(const std::wstring&)>& existe) {
  if (!tipos::es_nombre_de_archivo_valido(nombre) || tipos::es_tipo_prohibido(nombre)) {
    return std::nullopt;
  }
  std::wstring ancho = a_utf16(nombre);
  if (ancho.empty() || carpeta.empty()) {
    return std::nullopt;
  }
  const std::size_t fijo = carpeta.size() + 1 + 5 + 6;
  if (fijo + 8 > tipos::kMaximoCaracteresRuta) {
    return std::nullopt;
  }
  ancho = tipos::acortar_nombre(ancho, tipos::kMaximoCaracteresRuta - fijo);
  const std::size_t pos = ancho.rfind(L'.');
  std::wstring base = ancho;
  std::wstring extension;
  if (pos != std::wstring::npos && pos != 0) {
    base = ancho.substr(0, pos);
    extension = ancho.substr(pos);
  }
  std::wstring ruta = carpeta + L'\\' + ancho;
  if (!existe(ruta) && !existe(ruta + kExtensionParte)) {
    return ruta;
  }
  for (std::size_t n = 2; n <= kMaximoRepetidos; ++n) {
    ruta = carpeta + L'\\' + base + L" (" + std::to_wstring(n) + L")" + extension;
    if (!existe(ruta) && !existe(ruta + kExtensionParte)) {
      return ruta;
    }
  }
  return std::nullopt;
}

bool existe_archivo(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::string nombre_de_ruta(const std::wstring& ruta) {
  const std::size_t pos = ruta.find_last_of(L"\\/");
  return a_utf8(pos != std::wstring::npos ? std::wstring_view(ruta).substr(pos + 1) : std::wstring_view(ruta));
}

bool es_peligroso_en_windows(const std::wstring& ruta) {
  const std::size_t barra = ruta.find_last_of(L"/\\");
  const std::wstring_view nombre =
      barra != std::wstring::npos ? std::wstring_view(ruta).substr(barra + 1) : std::wstring_view(ruta);
  if (tipos::es_peligroso(a_utf8(nombre))) {
    return true;
  }
  const std::size_t punto = nombre.find_last_of(L'.');
  if (punto == std::wstring_view::npos || punto + 1 >= nombre.size()) {
    return false;
  }
  static const HMODULE shlwapi = LoadLibraryW(L"shlwapi.dll");
  using Peligrosa = BOOL(WINAPI*)(PCWSTR);
  static const auto peligrosa =
      shlwapi != nullptr ? reinterpret_cast<Peligrosa>(GetProcAddress(shlwapi, "AssocIsDangerous")) : nullptr;
  return peligrosa != nullptr && peligrosa(nombre.substr(punto).data()) != FALSE;
}

bool marcar_de_internet(const std::wstring& ruta) {
  IAttachmentExecute* adjunto = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_AttachmentServices, nullptr, CLSCTX_INPROC_SERVER, IID_IAttachmentExecute,
                                reinterpret_cast<void**>(&adjunto));
  if (!SUCCEEDED(hr) || adjunto == nullptr) {
    return false;
  }
  constexpr GUID kVentrik = {0x6B1C2F4E, 0x8D3A, 0x4E71, {0x9A, 0x52, 0x3C, 0x7E, 0x10, 0xB4, 0xD9, 0x26}};
  hr = adjunto->SetClientGuid(kVentrik);
  if (!SUCCEEDED(hr)) {
    adjunto->Release();
    return false;
  }
  hr = adjunto->SetLocalPath(ruta.c_str());
  if (!SUCCEEDED(hr)) {
    adjunto->Release();
    return false;
  }
  hr = adjunto->SetSource(L"https://ventrik.invalid/");
  if (!SUCCEEDED(hr)) {
    adjunto->Release();
    return false;
  }
  hr = adjunto->Save();
  adjunto->Release();
  return SUCCEEDED(hr);
}

bool abrir_archivo(void* ventana, const std::wstring& ruta) {
  return en_otro_hilo_con_com([ventana, ruta]() {
    SHELLEXECUTEINFOW info = {};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOASYNC;
    info.hwnd = static_cast<HWND>(ventana);
    info.lpVerb = nullptr;
    info.lpFile = ruta.c_str();
    info.nShow = SW_SHOWNORMAL;
    ShellExecuteExW(&info);
  });
}

bool mostrar_en_carpeta(const std::wstring& ruta) {
  const ConCom com;
  LPITEMIDLIST lista = nullptr;
  SFGAOF atributos = 0;
  const HRESULT hr = SHParseDisplayName(ruta.c_str(), nullptr, &lista, 0, &atributos);
  if (!SUCCEEDED(hr) || lista == nullptr) {
    return false;
  }
  const HRESULT hecho = SHOpenFolderAndSelectItems(lista, 0, nullptr, 0);
  CoTaskMemFree(lista);
  return SUCCEEDED(hecho);
}

bool se_baja_solo(const protocolo::Adjunto& adjunto, std::uint64_t tope, std::uint64_t bajado_hoy) {
  return tope > 0 && protocolo::es_tamano_de_archivo_valido(adjunto.tamano) && adjunto.tamano <= tope &&
         bajado_hoy <= kTopeBajadaSolaPorDia && adjunto.tamano <= kTopeBajadaSolaPorDia - bajado_hoy &&
         protocolo::marca_para_mostrar(adjunto.marca) == protocolo::EstadoArchivo::analizado &&
         tipos::es_nombre_de_archivo_valido(adjunto.nombre) && !tipos::es_tipo_prohibido(adjunto.nombre) &&
         tipos::se_puede_bajar_solo(adjunto.nombre);
}

}
