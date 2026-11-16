#include <windows.h>
#include "relay/registro_relay.h"
#include "relay/filtros.h"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace ventrik::relay {

Clave clave_de(EventoRelay evento) {
  switch (evento) {
    case EventoRelay::arranco: return Clave::relay_evento_arranco;
    case EventoRelay::anotado: return Clave::relay_evento_anotado;
    case EventoRelay::se_fue: return Clave::relay_evento_se_fue;
    case EventoRelay::cedido: return Clave::relay_evento_cedido;
    case EventoRelay::lleno: return Clave::relay_evento_lleno;
    case EventoRelay::firma_invalida: return Clave::relay_evento_firma_invalida;
    case EventoRelay::prueba_de_trabajo_mala: return Clave::relay_evento_prueba_de_trabajo_mala;
    case EventoRelay::demasiado_rapido: return Clave::relay_evento_demasiado_rapido;
    case EventoRelay::bloqueada: return Clave::relay_evento_bloqueada;
    case EventoRelay::puente_sin_servidor: return Clave::relay_evento_puente_sin_servidor;
    case EventoRelay::puente_vencido: return Clave::relay_evento_puente_vencido;
    case EventoRelay::pase_invalido: return Clave::relay_evento_pase_invalido;
    case EventoRelay::sobre_el_tope: return Clave::relay_evento_sobre_el_tope;
    case EventoRelay::cortada_por_el_servidor: return Clave::relay_evento_cortada_por_el_servidor;
    case EventoRelay::cuota_agotada: return Clave::relay_evento_cuota_agotada;
    case EventoRelay::no_es_tls: return Clave::relay_evento_no_es_tls;
    case EventoRelay::prueba_de_puerto: return Clave::relay_evento_prueba_de_puerto;
    case EventoRelay::voz_confirmada: return Clave::relay_evento_voz_confirmada;
    case EventoRelay::cerrando: return Clave::relay_evento_cerrando;
    default: break;
  }
  return Clave::relay_evento_cerrando;
}

ArchivoDeRegistro::ArchivoDeRegistro(std::wstring ruta, std::uint64_t maximo, std::chrono::milliseconds edad)
    : ruta_(std::move(ruta)), maximo_(maximo), edad_(edad) {
  abrir(false);
}

ArchivoDeRegistro::~ArchivoDeRegistro() {
  if (archivo_ != nullptr) CloseHandle(static_cast<HANDLE>(archivo_));
}

bool ArchivoDeRegistro::abierto() const { return archivo_ != nullptr; }

void ArchivoDeRegistro::abrir(bool rotar) {
  if (archivo_ != nullptr) {
    CloseHandle(static_cast<HANDLE>(archivo_));
    archivo_ = nullptr;
  }
  WIN32_FILE_ATTRIBUTE_DATA datos{};
  std::uint64_t tamano = 0;
  if (GetFileAttributesExW(ruta_.c_str(), GetFileExInfoStandard, &datos) != 0) {
    tamano = (static_cast<std::uint64_t>(datos.nFileSizeHigh) << 32) | datos.nFileSizeLow;
  }
  if (rotar || tamano > maximo_) {
    MoveFileExW(ruta_.c_str(), (ruta_ + L".anterior").c_str(), MOVEFILE_REPLACE_EXISTING);
    tamano = 0;
  }
  HANDLE h = CreateFileW(ruta_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  archivo_ = (h == INVALID_HANDLE_VALUE) ? nullptr : h;
  tamano_ = tamano;
  abierto_ms_ = ahora_ms_de_pared();
}

void ArchivoDeRegistro::escribir(std::string_view linea) {
  std::string salida;
  const auto dos = [&salida](int v) {
    if (v < 10) salida.push_back('0');
    salida += std::to_string(v);
  };
  SYSTEMTIME t{};
  GetLocalTime(&t);
  salida += std::to_string(t.wYear) + "-";
  dos(t.wMonth);
  salida.push_back('-');
  dos(t.wDay);
  salida.push_back(' ');
  dos(t.wHour);
  salida.push_back(':');
  dos(t.wMinute);
  salida.push_back(':');
  dos(t.wSecond);
  salida.push_back(' ');
  salida.append(linea);
  salida += "\r\n";
  const std::uint64_t largo = static_cast<std::uint64_t>(salida.size());
  std::lock_guard<std::mutex> g(candado_);
  const std::uint64_t ahora = ahora_ms_de_pared();
  if (tamano_ + largo > maximo_ ||
      (ahora >= abierto_ms_ && ahora - abierto_ms_ >= static_cast<std::uint64_t>(edad_.count()))) {
    abrir(true);
  }
  if (archivo_ == nullptr) return;
  DWORD escritos = 0;
  if (WriteFile(static_cast<HANDLE>(archivo_), salida.data(), static_cast<DWORD>(largo), &escritos,
                nullptr) != 0) {
    tamano_ += static_cast<std::uint64_t>(escritos);
  }
}

RegistroDelRelay::RegistroDelRelay(Idioma idioma, servidor::Registro::Escribir escribir)
    : idioma_(idioma),
      registro_(std::move(escribir), std::string(texto(idioma, Clave::relay_avisos_perdidos))) {}

std::size_t RegistroDelRelay::veces(EventoRelay evento) const {
  if (evento >= EventoRelay::cantidad) return 0;
  return veces_[static_cast<std::size_t>(evento)].load();
}

void RegistroDelRelay::avisar(EventoRelay evento, std::string_view detalle) {
  if (evento >= EventoRelay::cantidad) return;
  veces_[static_cast<std::size_t>(evento)].fetch_add(1);
  std::string linea(texto(idioma_, clave_de(evento)));
  if (!detalle.empty()) {
    linea.push_back(' ');
    linea.append(detalle);
  }
  registro_.agregar(std::move(linea));
}

void RegistroDelRelay::avisar(EventoRelay evento, const red::Direccion& ip, Instante ahora) {
  if (evento >= EventoRelay::cantidad) return;
  veces_[static_cast<std::size_t>(evento)].fetch_add(1);
  std::lock_guard<std::mutex> g(candado_);
  const auto llave = std::make_pair(static_cast<int>(evento), bloque_de(ip, 48));
  const auto it = silencio_.find(llave);
  if (it != silencio_.end()) {
    if (ahora - it->second < kSilencioPorIp) return;
  } else if (silencio_.size() >= kMaximoSilencios) {
    for (auto i = silencio_.begin(); i != silencio_.end();) {
      if (ahora - i->second >= kSilencioPorIp) i = silencio_.erase(i);
      else ++i;
    }
    if (silencio_.size() >= kMaximoSilencios) {
      const auto llave_perdidos = std::make_pair(static_cast<int>(EventoRelay::cantidad), red::ClaveDeIp{});
      const auto it_perdidos = silencio_.find(llave_perdidos);
      if (it_perdidos == silencio_.end()) {
        silencio_[llave_perdidos] = ahora;
        registro_.agregar(std::string(texto(idioma_, Clave::relay_avisos_perdidos)) + " " +
                          std::string(texto(idioma_, clave_de(evento))) + " " + red::a_texto(ip));
      } else {
        if (ahora - it_perdidos->second >= kSilencioPorIp) {
          silencio_[llave_perdidos] = ahora;
          registro_.agregar(std::string(texto(idioma_, Clave::relay_avisos_perdidos)) + " " +
                            std::string(texto(idioma_, clave_de(evento))) + " " + red::a_texto(ip));
        }
      }
      return;
    }
  }
  silencio_[llave] = ahora;
  registro_.agregar(std::string(texto(idioma_, clave_de(evento))) + " " + red::a_texto(ip));
}

}
