#include "common/protocol/libreta_nodos.h"
#include "common/protocol/caminos.h"
#include <algorithm>

namespace ventrik::protocolo {

namespace {
std::uint8_t ceros_altos(std::uint8_t valor) {
  std::uint8_t ceros = 0;
  for (std::uint8_t mascara = std::uint8_t{0x80};
       mascara != 0 && (valor & mascara) == 0;
       mascara = static_cast<std::uint8_t>(mascara >> 1)) {
    ++ceros;
  }
  return ceros;
}
std::vector<Nodo>::iterator buscar_por_id(std::vector<Nodo>& lista,
    const cifrado::Huella::Bytes& id) {
  return std::find_if(lista.begin(), lista.end(),
      [&id](const Nodo& n) { return n.id == id; });
}
std::size_t contar_en_cubeta(const std::vector<Nodo>& lista,
    const cifrado::Huella::Bytes& propia, std::size_t cubeta) {
  std::size_t c = 0;
  for (const Nodo& n : lista) {
    if (cubeta_de(propia, n.id) == cubeta) ++c;
  }
  return c;
}
void contar_red(const std::vector<Nodo>& lista,
    const red::ClaveDeIp& clave, const cifrado::Huella::Bytes& propia,
    std::size_t cubeta, std::size_t& total, std::size_t& en_cubeta) {
  for (const Nodo& n : lista) {
    if (red_del_nodo(n.direccion) == clave) {
      ++total;
      if (cubeta_de(propia, n.id) == cubeta) ++en_cubeta;
    }
  }
}
void borrar_primero_en_cubeta(std::vector<Nodo>& lista,
    const cifrado::Huella::Bytes& propia, std::size_t cubeta) {
  for (auto it = lista.begin(); it != lista.end(); ++it) {
    if (cubeta_de(propia, it->id) == cubeta) {
      lista.erase(it);
      return;
    }
  }
}
}

std::size_t cubeta_de(const cifrado::Huella::Bytes& propia,
    const cifrado::Huella::Bytes& id) {
  for (std::size_t i = 0; i < propia.size(); ++i) {
    std::uint8_t distancia = static_cast<std::uint8_t>(propia[i] ^ id[i]);
    if (distancia != 0) return i * 8 + ceros_altos(distancia);
  }
  return kCubetaPropia;
}
red::ClaveDeIp red_del_nodo(const red::Direccion& direccion) {
  const red::Direccion dir = red::normalizada(direccion);
  red::ClaveDeIp clave = red::clave_de_ip(dir);
  if (dir.familia == red::Familia::ipv4) {
    clave[15] = std::uint8_t{0};
  } else {
    for (std::size_t i = 6; i < clave.size(); ++i) clave[i] = std::uint8_t{0};
  }
  return clave;
}
Anotado anotar_nodo(LibretaDeNodos& libreta,
    const cifrado::Huella::Bytes& id,
    const red::Direccion& direccion,
    std::uint64_t ahora) {
  const red::Direccion dir = red::normalizada(direccion);
  if (id == libreta.propia || dir.zona != 0 ||
      !es_direccion_aceptable(dir, ReglasDeEnlace{}))
    return Anotado::rechazado;
  auto it_act = buscar_por_id(libreta.activos, id);
  if (it_act != libreta.activos.end()) {
    if (it_act->direccion == dir) {
      it_act->visto = ahora;
      it_act->fallos = 0;
      std::rotate(it_act, it_act + 1, libreta.activos.end());
      return Anotado::actualizado;
    }
    libreta.activos.erase(it_act);
  }
  auto it_esp = buscar_por_id(libreta.espera, id);
  if (it_esp != libreta.espera.end()) libreta.espera.erase(it_esp);
  std::size_t c = cubeta_de(libreta.propia, id);
  red::ClaveDeIp r = red_del_nodo(dir);
  std::size_t en_red = 0, en_red_cubeta = 0;
  contar_red(libreta.activos, r, libreta.propia, c, en_red, en_red_cubeta);
  contar_red(libreta.espera, r, libreta.propia, c, en_red, en_red_cubeta);
  if (en_red_cubeta >= kNodosDeUnaRedPorCubeta ||
      en_red >= kNodosDeUnaRedEnLibreta)
    return Anotado::rechazado;
  if (contar_en_cubeta(libreta.activos, libreta.propia, c) < kNodosPorCubeta &&
      libreta.activos.size() < kMaximoNodosEnLibreta) {
    libreta.activos.push_back(Nodo{id, dir, ahora, std::uint8_t{0}});
    return Anotado::agregado;
  }
  if (contar_en_cubeta(libreta.espera, libreta.propia, c) >= kEsperaPorCubeta) {
    borrar_primero_en_cubeta(libreta.espera, libreta.propia, c);
  } else if (libreta.espera.size() >= kMaximoNodosEnEspera) {
    libreta.espera.erase(libreta.espera.begin());
  }
  libreta.espera.push_back(Nodo{id, dir, ahora, std::uint8_t{0}});
  return Anotado::en_espera;
}

}
