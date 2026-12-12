#include "client/explorar_publicos.h"

#include <algorithm>
#include <utility>

namespace ventrik::cliente {

std::vector<protocolo::RelayConocido> directorios_para_mirar(
    const Guardados& guardados, const std::optional<protocolo::RelayConocido>& oficial) {
  std::vector<protocolo::RelayConocido> lista;
  if (oficial.has_value() && ajuste_o(guardados, Ajuste::directorio_oficial, kDirectorioOficialDeFabrica) != 0) {
    protocolo::RelayConocido directorio = *oficial;
    if (ajuste_o(guardados, Ajuste::directorio_oficial_local, kDirectorioOficialLocalDeFabrica) != 0) {
      directorio.camino = decltype(directorio.camino){
          protocolo::TipoDeCamino::ipv4, red::Direccion{0x7F000001u, red::kPuertoDirectorio}, ""};
    }
    lista.push_back(std::move(directorio));
  }
  for (const protocolo::RelayConocido& directorio : guardados.directorios) {
    const bool ya_esta = std::any_of(lista.begin(), lista.end(), [&directorio](const protocolo::RelayConocido& otro) {
      return otro.huella == directorio.huella;
    });
    if (!ya_esta) {
      lista.push_back(directorio);
    }
  }
  return lista;
}

std::string nombre_para_mostrar(const protocolo::RelayConocido& directorio) {
  if (directorio.nombre.empty()) {
    return red::a_texto(directorio.camino.direccion);
  }
  return directorio.nombre;
}

bool hay_que_bajar(std::uint64_t fecha_ms, std::uint64_t ahora_ms) {
  return fecha_ms == 0 || fecha_ms > ahora_ms || ahora_ms - fecha_ms >= 300000ull;
}

ExplorarPublicos::ExplorarPublicos(std::function<void()> al_cambiar, Medidores medidores)
    : al_cambiar_(std::move(al_cambiar)), medidores_(std::move(medidores)) {}

ExplorarPublicos::~ExplorarPublicos() {
  {
    std::lock_guard<std::mutex> guarda(candado_);
    salir_ = true;
    cortar_ = true;
  }
  corte_.despertar();
  aviso_.despertar();
  if (hilo_.joinable()) {
    hilo_.join();
  }
}

void ExplorarPublicos::cerrar() {
  {
    std::lock_guard<std::mutex> guarda(candado_);
    pedido_.reset();
    ++apertura_;
    cortar_ = true;
  }
  corte_.despertar();
}

void ExplorarPublicos::medir(const protocolo::FichaPublica& ficha) {
  {
    std::lock_guard<std::mutex> guarda(candado_);
    por_medir_ = ficha;
  }
  aviso_.despertar();
}

void ExplorarPublicos::visibles(std::vector<protocolo::RelayDeFicha> relays) {
  bool cambio = false;
  {
    std::lock_guard<std::mutex> guarda(candado_);
    cambio = visibles_.size() != relays.size();
    for (std::size_t i = 0; !cambio && i < relays.size(); ++i) {
      cambio = clave_de_relay(visibles_[i]) != clave_de_relay(relays[i]);
    }
    visibles_ = std::move(relays);
  }
  if (cambio) {
    aviso_.despertar();
  }
}

void ExplorarPublicos::bajar_de_nuevo() {
  {
    std::lock_guard<std::mutex> guarda(candado_);
    bajar_ya_ = true;
  }
  aviso_.despertar();
}

std::optional<EstadoPublicos> ExplorarPublicos::novedades() {
  std::lock_guard<std::mutex> guarda(candado_);
  if (!hay_novedades_) {
    return std::nullopt;
  }
  std::vector<protocolo::FichaPublica> fichas = std::move(estado_.fichas);
  estado_.fichas.clear();
  EstadoPublicos salida = estado_;
  salida.fichas = std::move(fichas);
  estado_.lista_nueva = false;
  estado_.respondio.reset();
  hay_novedades_ = false;
  return salida;
}

bool ExplorarPublicos::publicar(std::uint64_t apertura, const std::function<void(EstadoPublicos&)>& cambio) {
  {
    std::lock_guard<std::mutex> guarda(candado_);
    if (apertura != apertura_) {
      return false;
    }
    cambio(estado_);
    hay_novedades_ = true;
  }
  if (al_cambiar_) {
    al_cambiar_();
  }
  return true;
}

}
