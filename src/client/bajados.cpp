#include <algorithm>
#include <system_error>
#include <utility>

struct IUnknown;
#include <windows.h>

#include "client/bajados.h"
#include "client/descargas.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"
#include "common/utf.h"

namespace ventrik::cliente {
namespace {
VistaDeArchivo vista_de(const PedidoDeComprobacion& pedido, Fase fase) {
  VistaDeArchivo vista;
  vista.archivo = pedido.archivo;
  vista.nombre = pedido.nombre;
  vista.tamano = pedido.tamano;
  vista.hecho = pedido.tamano;
  vista.huella = pedido.huella;
  vista.fase = fase;
  return vista;
}
}

Comprobado comprobar_archivo(const std::wstring& ruta, std::uint64_t tamano, const protocolo::HuellaArchivo& huella,
                             const std::function<bool()>& seguir) {
  WIN32_FILE_ATTRIBUTE_DATA atributos{};
  if (GetFileAttributesExW(ruta.c_str(), GetFileExInfoStandard, &atributos) == FALSE) {
    const DWORD error = GetLastError();
    if (error == ERROR_SHARING_VIOLATION) {
      WIN32_FIND_DATAW encontrado{};
      const HANDLE busqueda = FindFirstFileW(ruta.c_str(), &encontrado);
      if (busqueda == INVALID_HANDLE_VALUE) {
        return Comprobado::no_esta;
      }
      FindClose(busqueda);
      if ((encontrado.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return Comprobado::no_esta;
      }
      const std::uint64_t largo_encontrado = (static_cast<std::uint64_t>(encontrado.nFileSizeHigh) << 32) |
                                             static_cast<std::uint64_t>(encontrado.nFileSizeLow);
      if (largo_encontrado != tamano) {
        return Comprobado::distinto;
      }
    } else {
      return Comprobado::no_esta;
    }
  } else {
    if ((atributos.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
      return Comprobado::no_esta;
    }
    const std::uint64_t largo_encontrado = (static_cast<std::uint64_t>(atributos.nFileSizeHigh) << 32) |
                                           static_cast<std::uint64_t>(atributos.nFileSizeLow);
    if (largo_encontrado != tamano) {
      return Comprobado::distinto;
    }
  }

  const HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
      return Comprobado::no_esta;
    }
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION) {
      return Comprobado::solo_nombre_y_tamano;
    }
    return Comprobado::distinto;
  }
  const antivirus::Manija manija(h);

  const auto largo = largo_de(manija.get());
  if (!largo) {
    return Comprobado::solo_nombre_y_tamano;
  }
  if (*largo != tamano) {
    return Comprobado::distinto;
  }

  const std::size_t tam_bloque = static_cast<std::size_t>(std::min<std::uint64_t>(tamano, kBytesDeLectura));
  std::vector<std::uint8_t> bloque(tam_bloque);
  SumaSha256 suma;
  std::uint64_t desde = 0;
  while (desde < tamano) {
    if (!seguir()) {
      return Comprobado::cortado;
    }
    const std::uint64_t falta = tamano - desde;
    const std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(falta, tam_bloque));
    if (!leer_tramo(manija.get(), desde, gsl::span<std::uint8_t>(bloque.data(), n))) {
      const DWORD error = GetLastError();
      const auto ahora = largo_de(manija.get());
      if (ahora && *ahora != tamano) {
        return Comprobado::distinto;
      }
      if (error == ERROR_LOCK_VIOLATION) {
        return Comprobado::solo_nombre_y_tamano;
      }
      return Comprobado::distinto;
    }
    suma.sumar(gsl::span<const std::uint8_t>(bloque.data(), n));
    desde += n;
  }

  const auto al_final = largo_de(manija.get());
  if (al_final && *al_final != tamano) {
    return Comprobado::distinto;
  }
  if (suma.terminar() == huella) {
    return Comprobado::coincide;
  }
  return Comprobado::distinto;
}

std::vector<std::wstring> rutas_posibles(const std::wstring& carpeta, std::string_view nombre) {
  std::vector<std::wstring> rutas;
  const auto existe = [&rutas](const std::wstring& ruta) {
    rutas.push_back(ruta);
    return true;
  };
  ruta_para_guardar(carpeta, nombre, existe);
  return rutas;
}

bool tiene_marca_de_internet(const std::wstring& ruta) {
  return GetFileAttributesW((ruta + L":Zone.Identifier").c_str()) != INVALID_FILE_ATTRIBUTES;
}

ResultadoDeComprobacion comprobar(const PedidoDeComprobacion& pedido, const std::function<bool()>& seguir) {
  try {
    ResultadoDeComprobacion resultado;
    resultado.pedido = pedido;

    if (!pedido.ruta.empty()) {
      resultado.resultado = comprobar_archivo(pedido.ruta, pedido.tamano, pedido.huella, seguir);
      resultado.ruta = pedido.ruta;
    } else {
      const auto rutas = rutas_posibles(pedido.carpeta, pedido.nombre);
      bool coincidio = false;
      bool hubo_solo_nombre = false;
      std::wstring ruta_solo_nombre;
      for (const auto& ruta : rutas) {
        if (!seguir()) {
          resultado.resultado = Comprobado::cortado;
          resultado.ruta.clear();
          resultado.sin_marca = false;
          return resultado;
        }
        const Comprobado visto = comprobar_archivo(ruta, pedido.tamano, pedido.huella, seguir);
        if (visto == Comprobado::coincide) {
          resultado.resultado = Comprobado::coincide;
          resultado.ruta = ruta;
          coincidio = true;
          break;
        }
        if (visto == Comprobado::cortado) {
          resultado.resultado = Comprobado::cortado;
          resultado.ruta.clear();
          resultado.sin_marca = false;
          return resultado;
        }
        if (visto == Comprobado::solo_nombre_y_tamano && !hubo_solo_nombre) {
          hubo_solo_nombre = true;
          ruta_solo_nombre = ruta;
        }
      }
      if (!coincidio) {
        if (hubo_solo_nombre) {
          resultado.resultado = Comprobado::solo_nombre_y_tamano;
          resultado.ruta = ruta_solo_nombre;
        } else {
          resultado.resultado = Comprobado::no_esta;
          resultado.ruta.clear();
        }
      }
    }

    if (resultado.resultado == Comprobado::coincide || resultado.resultado == Comprobado::solo_nombre_y_tamano) {
      resultado.sin_marca = !tiene_marca_de_internet(resultado.ruta);
    } else {
      resultado.sin_marca = false;
    }
    return resultado;
  } catch (const std::exception&) {
    ResultadoDeComprobacion resultado;
    resultado.pedido = pedido;
    if (!pedido.ruta.empty()) {
      resultado.resultado = Comprobado::solo_nombre_y_tamano;
      resultado.ruta = pedido.ruta;
    } else {
      resultado.resultado = Comprobado::no_esta;
      resultado.ruta.clear();
    }
    resultado.sin_marca = false;
    return resultado;
  }
}

AlAbrir al_abrir(const ResultadoDeComprobacion& resultado) {
  if (resultado.resultado == Comprobado::coincide) {
    return AlAbrir::abrir;
  }
  if (resultado.resultado == Comprobado::solo_nombre_y_tamano) {
    if (resultado.pedido.sin_huella_aceptado) {
      return AlAbrir::abrir;
    }
    return AlAbrir::preguntar_sin_huella;
  }
  return AlAbrir::avisar_cambio;
}

Comprobador::Comprobador(std::function<void()> al_terminar) : al_terminar_(std::move(al_terminar)) {}

Comprobador::~Comprobador() {
  seguir_ = false;
  if (hilo_.joinable()) {
    hilo_.join();
  }
}

void Comprobador::pedir(PedidoDeComprobacion pedido) {
  bool arrancar = false;
  {
    const std::lock_guard<std::mutex> guardia(candado_);
    if (en_curso_ && en_curso_->archivo == pedido.archivo && en_curso_->ruta == pedido.ruta && en_curso_->para_abrir == pedido.para_abrir) {
      return;
    }
    const auto ya_esta =
        std::find_if(pendientes_.begin(), pendientes_.end(), [&pedido](const PedidoDeComprobacion& otro) {
          return otro.archivo == pedido.archivo && otro.ruta == pedido.ruta && otro.para_abrir == pedido.para_abrir;
        });
    if (ya_esta != pendientes_.end()) {
      return;
    }
    if (pedido.para_abrir) {
      para_abrir_esperando_ = true;
      pendientes_.push_front(std::move(pedido));
    } else {
      pendientes_.push_back(std::move(pedido));
    }
    if (!corriendo_) {
      corriendo_ = true;
      arrancar = true;
    }
  }
  if (arrancar) {
    if (hilo_.joinable()) {
      hilo_.join();
    }
    try {
      hilo_ = std::thread([this] { correr(); });
    } catch (const std::system_error&) {
      const std::lock_guard<std::mutex> guardia(candado_);
      corriendo_ = false;
      pendientes_.clear();
    }
  }
}

std::vector<ResultadoDeComprobacion> Comprobador::tomar() {
  const std::lock_guard<std::mutex> guardia(candado_);
  return std::exchange(listos_, {});
}

bool Comprobador::ocupado() const {
  const std::lock_guard<std::mutex> guardia(candado_);
  return corriendo_;
}

void Comprobador::correr() {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  for (;;) {
    PedidoDeComprobacion pedido;
    {
      const std::lock_guard<std::mutex> guardia(candado_);
      if (!seguir_.load() || pendientes_.empty()) {
        corriendo_ = false;
        break;
      }
      pedido = std::move(pendientes_.front());
      pendientes_.pop_front();
      en_curso_ = pedido;
      para_abrir_esperando_ = std::any_of(pendientes_.begin(), pendientes_.end(), [](const PedidoDeComprobacion& p) { return p.para_abrir; });
    }
    ResultadoDeComprobacion resultado = comprobar(pedido, [this, &pedido] {
      return seguir_.load() && (pedido.para_abrir || !para_abrir_esperando_.load());
    });
    {
      const std::lock_guard<std::mutex> guardia(candado_);
      en_curso_.reset();
      if (resultado.resultado == Comprobado::cortado && seguir_.load()) {
        auto it = std::find_if(pendientes_.begin(), pendientes_.end(), [](const PedidoDeComprobacion& p) { return !p.para_abrir; });
        pendientes_.insert(it, std::move(resultado.pedido));
      } else if (resultado.resultado != Comprobado::cortado) {
        listos_.push_back(std::move(resultado));
      }
    }
    if (resultado.resultado != Comprobado::cortado && al_terminar_) {
      al_terminar_();
    }
  }
  if (al_terminar_) {
    al_terminar_();
  }
}

Recordados::Recordados(std::function<void()> al_terminar) : comprobador_(std::move(al_terminar)) {}

void Recordados::poner(VistaDeArchivo vista) {
  const auto ya_esta = std::find_if(vistas_.begin(), vistas_.end(),
                                    [&vista](const VistaDeArchivo& otra) { return otra.archivo == vista.archivo; });
  if (ya_esta != vistas_.end()) {
    *ya_esta = std::move(vista);
  } else {
    vistas_.push_back(std::move(vista));
  }
}

std::vector<protocolo::IdArchivo> Recordados::pisadas_por(const VistaDeArchivo& vista) {
  std::vector<protocolo::IdArchivo> ids;
  if (vista.fase == Fase::lista && !vista.ruta.empty()) {
    for (auto& v : vistas_) {
      if (v.archivo != vista.archivo && v.fase == Fase::lista && v.ruta == vista.ruta && v.huella != vista.huella) {
        v.fase = Fase::fallo;
        v.falla = Falla::cambio_en_la_carpeta;
        v.ruta.clear();
        v.sin_marca = false;
        v.sin_huella = false;
        ids.push_back(*v.archivo);
      }
    }
  }
  return ids;
}

bool Recordados::comprobar(const protocolo::Adjunto& adjunto, const Guardados& guardados,
                           const ServidorGuardado& servidor, const std::wstring& carpeta) {
  PedidoDeComprobacion pedido;
  pedido.archivo = adjunto.id;
  pedido.nombre = adjunto.nombre;
  pedido.tamano = adjunto.tamano;
  pedido.huella = adjunto.huella;
  pedido.carpeta = carpeta;
  bool puesta = false;
  const BajadaRecordada* bajada = bajada_de(guardados, servidor, adjunto.id);
  if (bajada != nullptr && bajada->huella == adjunto.huella && bajada->tamano == adjunto.tamano) {
    pedido.ruta = a_utf16(bajada->ruta);
    poner(vista_de(pedido, Fase::comprobando));
    puesta = true;
  }
  comprobador_.pedir(std::move(pedido));
  return puesta;
}

bool Recordados::abrir(const std::wstring& ruta, bool sin_huella_aceptado,
                       const std::vector<VistaDeArchivo>& del_motor) {
  const auto sirve = [&ruta](const VistaDeArchivo& vista) {
    return !vista.subida && vista.fase == Fase::lista && vista.archivo.has_value() &&
           vista.huella != protocolo::HuellaArchivo{} && vista.ruta == ruta;
  };
  const VistaDeArchivo* elegida = nullptr;
  const auto en_vistas = std::find_if(vistas_.begin(), vistas_.end(), sirve);
  if (en_vistas != vistas_.end()) {
    elegida = &*en_vistas;
  } else {
    const auto en_motor = std::find_if(del_motor.rbegin(), del_motor.rend(), sirve);
    if (en_motor != del_motor.rend()) {
      elegida = &*en_motor;
    }
  }
  if (elegida == nullptr) {
    return false;
  }
  PedidoDeComprobacion pedido{*elegida->archivo, elegida->nombre, elegida->tamano, elegida->huella,
                              elegida->ruta,     {},              true,            sin_huella_aceptado};
  poner(vista_de(pedido, Fase::comprobando));
  comprobador_.pedir(std::move(pedido));
  return true;
}

CambiosDeRecordados Recordados::anotar(const std::vector<VistaDeArchivo>& del_motor, Guardados& guardados,
                                       const ServidorGuardado& servidor) {
  CambiosDeRecordados cambios;
  std::vector<std::uint32_t> siguen;
  for (const auto& vista : del_motor) {
    if (vista.subida || vista.fase != Fase::lista || !vista.archivo.has_value() || vista.ruta.empty() ||
        vista.huella == protocolo::HuellaArchivo{}) {
      continue;
    }
    siguen.push_back(vista.id);
    if (std::find(anotadas_.begin(), anotadas_.end(), vista.id) != anotadas_.end()) {
      continue;
    }
    poner(vista);
    cambios.vistas = true;
    BajadaRecordada b;
    b.archivo = *vista.archivo;
    b.tamano = vista.tamano;
    b.huella = vista.huella;
    b.ruta = a_utf8(vista.ruta);
    cambios.guardar = recordar_bajada(guardados, servidor, std::move(b)) || cambios.guardar;
    for (const auto& id : pisadas_por(vista)) {
      cambios.guardar = olvidar_bajada(guardados, servidor, id) || cambios.guardar;
    }
  }
  anotadas_ = std::move(siguen);
  return cambios;
}

CambiosDeRecordados Recordados::tomar(Guardados& guardados, const ServidorGuardado& servidor) {
  CambiosDeRecordados cambios;
  for (auto& r : comprobador_.tomar()) {
    if (r.resultado == Comprobado::cortado) {
      continue;
    }
    if (!r.pedido.para_abrir) {
      const auto mas_nueva = std::find_if(vistas_.begin(), vistas_.end(), [&r](const VistaDeArchivo& vista) {
        return vista.archivo == r.pedido.archivo && vista.fase != Fase::comprobando;
      });
      if (mas_nueva != vistas_.end()) {
        continue;
      }
    }
    VistaDeArchivo v = vista_de(r.pedido, Fase::lista);
    if (r.resultado == Comprobado::coincide) {
      v.ruta = r.ruta;
      v.sin_marca = r.sin_marca;
      poner(v);
      BajadaRecordada b;
      b.archivo = r.pedido.archivo;
      b.tamano = r.pedido.tamano;
      b.huella = r.pedido.huella;
      b.ruta = a_utf8(r.ruta);
      guardar_pendiente_ = recordar_bajada(guardados, servidor, std::move(b)) || guardar_pendiente_;
    } else if (r.resultado == Comprobado::solo_nombre_y_tamano) {
      v.ruta = r.ruta;
      v.sin_marca = r.sin_marca;
      v.sin_huella = true;
      poner(v);
    } else {
      if (!r.pedido.ruta.empty()) {
        v.fase = Fase::fallo;
        v.falla = r.resultado == Comprobado::distinto ? Falla::cambio_en_la_carpeta : Falla::no_esta_en_la_carpeta;
        poner(v);
      } else {
        vistas_.erase(std::remove_if(vistas_.begin(), vistas_.end(),
                                     [&r](const VistaDeArchivo& vista) { return vista.archivo == r.pedido.archivo; }),
                      vistas_.end());
      }
      guardar_pendiente_ = olvidar_bajada(guardados, servidor, r.pedido.archivo) || guardar_pendiente_;
    }
    cambios.vistas = true;
    if (r.pedido.para_abrir) {
      cambios.para_abrir.push_back(std::move(r));
    }
    for (const auto& id : pisadas_por(v)) {
      guardar_pendiente_ = olvidar_bajada(guardados, servidor, id) || guardar_pendiente_;
    }
  }
  cambios.guardar = guardar_pendiente_ && !comprobador_.ocupado();
  if (cambios.guardar) {
    guardar_pendiente_ = false;
  }
  return cambios;
}

}
