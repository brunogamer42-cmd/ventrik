#include "relay/puentes.h"
#include <algorithm>
#include <array>

namespace ventrik::relay {

namespace {
CubetaDeBytes& cubeta_de(ServidorAnotado& servidor, bool admitido) {
  if (admitido) {
    return servidor.velocidad;
  }
  return servidor.velocidad_otras;
}

bool vaciar(Punta& punta) {
  if (punta.enviado < punta.salida.size()) {
    const auto datos = gsl::span<const std::uint8_t>(punta.salida).subspan(punta.enviado);
    const std::optional<std::size_t> enviado = enviar_tcp(punta.socket, datos);
    if (!enviado) {
      return false;
    }
    punta.enviado += *enviado;
  }
  if (punta.enviado == punta.salida.size()) {
    punta.salida.clear();
    punta.enviado = 0;
  }
  return true;
}

std::size_t pasar(Punta& de, Punta& hacia, Puente& puente, ServidorAnotado& servidor, TablaDeServidores& tabla, CubetaDeBytes& total, Instante ahora) {
  const bool admitido = puente.etapa == EtapaPuente::admitido;
  if (!quiere_leer(de, hacia, servidor, total, admitido, ahora)) {
    return 0;
  }
  const std::uint64_t cabe = std::min<std::uint64_t>({kLecturaDePuente, cubeta_de(servidor, admitido).disponible(ahora), total.disponible(ahora)});
  std::array<std::uint8_t, kLecturaDePuente> lectura;
  const Leido leido = recibir_tcp(de.socket, gsl::span<std::uint8_t>(lectura.data(), static_cast<std::size_t>(cabe)));
  if (leido.estado == Lectura::cerrado) {
    de.cerrada = true;
    return 0;
  }
  if (leido.estado == Lectura::esperar) {
    return 0;
  }
  const auto datos = gsl::span<const std::uint8_t>(lectura.data(), leido.largo);
  if (!de.vigia.pasar(datos)) {
    puente.cortar = true;
    return 0;
  }
  hacia.salida.insert(hacia.salida.end(), datos.begin(), datos.end());
  cubeta_de(servidor, admitido).gastar(leido.largo);
  total.gastar(leido.largo);
  puente.ultimo_dato = ahora;
  if (!tabla.sumar_cuota(servidor, leido.largo, ahora)) {
    puente.cortar = true;
  }
  return leido.largo;
}
}

bool quiere_leer(const Punta& de, const Punta& hacia, ServidorAnotado& servidor, CubetaDeBytes& total, bool admitido, Instante ahora) {
  if (de.cerrada) {
    return false;
  }
  if (hacia.salida.size() >= kSalidaMaximaDePuente) {
    return false;
  }
  if (cubeta_de(servidor, admitido).disponible(ahora) == 0) {
    return false;
  }
  if (total.disponible(ahora) == 0) {
    return false;
  }
  return true;
}

std::size_t bombear(Puente& puente, ServidorAnotado& servidor, TablaDeServidores& tabla, CubetaDeBytes& total, const Permisos& listos, Instante ahora) {
  if (puente.etapa != EtapaPuente::unido && puente.etapa != EtapaPuente::admitido) {
    return 0;
  }
  if (listos.escribir_programa && !vaciar(puente.programa)) {
    puente.cortar = true;
  }
  if (listos.escribir_servidor && !vaciar(puente.punta_servidor)) {
    puente.cortar = true;
  }
  std::size_t movidos = 0;
  if (listos.leer_programa) {
    movidos += pasar(puente.programa, puente.punta_servidor, puente, servidor, tabla, total, ahora);
  }
  if (listos.leer_servidor) {
    movidos += pasar(puente.punta_servidor, puente.programa, puente, servidor, tabla, total, ahora);
  }
  if ((puente.programa.cerrada && puente.punta_servidor.salida.empty()) || (puente.punta_servidor.cerrada && puente.programa.salida.empty())) {
    puente.cortar = true;
  }
  return movidos;
}

}
