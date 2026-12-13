#include "directory/buzon.h"

#include "common/utf.h"

#include <windows.h>
#include <string>
#include <thread>
#include <utility>

namespace ventrik::directorio {

ColaDeConsola::ColaDeConsola(const red::Despertador& despertador, Idioma idioma)
    : despertador_(&despertador), idioma_(idioma) {}

bool ColaDeConsola::poner(std::string linea) {
  std::lock_guard<std::mutex> cerrojo(candado_);
  if (despertador_ == nullptr || lineas_.size() >= kMaximoLineasEnCola) {
    return false;
  }
  lineas_.push_back(std::move(linea));
  despertador_->despertar();
  return true;
}

std::vector<std::string> ColaDeConsola::tomar() {
  std::lock_guard<std::mutex> cerrojo(candado_);
  std::vector<std::string> salida;
  salida.swap(lineas_);
  return salida;
}

void ColaDeConsola::cerrar() {
  std::lock_guard<std::mutex> cerrojo(candado_);
  despertador_ = nullptr;
}

std::shared_ptr<ColaDeConsola> empezar_consola(const red::Despertador& despertador, Idioma idioma) {
  const HANDLE manija = GetStdHandle(STD_INPUT_HANDLE);
  DWORD modo = 0;
  if (manija == INVALID_HANDLE_VALUE || manija == nullptr || GetConsoleMode(manija, &modo) == 0) {
    return nullptr;
  }
  auto cola = std::make_shared<ColaDeConsola>(despertador, idioma);
  std::thread([cola, manija]() {
    std::wstring trabajo;
    bool descartando = false;
    for (;;) {
      wchar_t buffer[256];
      DWORD leidos = 0;
      if (ReadConsoleW(manija, buffer, 256, &leidos, nullptr) == 0 || leidos == 0) {
        return;
      }
      trabajo.append(buffer, static_cast<std::size_t>(leidos));
      for (;;) {
        const std::size_t corte = trabajo.find(L'\n');
        if (corte == std::wstring::npos) {
          break;
        }
        std::wstring linea = trabajo.substr(0, corte);
        trabajo.erase(0, corte + 1);
        if (descartando) {
          descartando = false;
          continue;
        }
        while (!linea.empty() && linea.back() == L'\r') {
          linea.pop_back();
        }
        if (!cola->poner(a_utf8(linea))) {
          return;
        }
      }
      if (!descartando && trabajo.size() > kMaximoLargoDeOrden) {
        if (!cola->poner(a_utf8(trabajo))) {
          return;
        }
        trabajo.clear();
        descartando = true;
      }
    }
  }).detach();
  return cola;
}

}
