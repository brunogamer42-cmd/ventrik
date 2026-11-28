#include "common/protocol/directorio_ficha.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/texto.h"
#include "common/utf.h"

namespace ventrik::protocolo {

bool es_ficha_valida(const Ficha& ficha) {
  if (!es_nombre_valido(ficha.nombre)) return false;
  if (ficha.descripcion.size() > kMaximoBytesDescripcion || cantidad_de_letras(ficha.descripcion) > kMaximoLetrasDescripcion ||
      !solo_caracteres_visibles(ficha.descripcion)) return false;
  const std::uint8_t categoria = static_cast<std::uint8_t>(ficha.categoria);
  if (categoria < 1 || categoria > 6) return false;
  if (ficha.etiquetas.size() > kMaximoEtiquetas) return false;
  for (const std::string& etiqueta : ficha.etiquetas) {
    if (etiqueta.empty() || etiqueta.size() > kMaximoBytesEtiqueta || cantidad_de_letras(etiqueta) > kMaximoLetrasEtiqueta ||
        !solo_caracteres_visibles(etiqueta)) return false;
  }
  if (!ficha.pais.empty()) {
    if (ficha.pais.size() != 2) return false;
    for (const char letra : ficha.pais) if (letra < 'A' || letra > 'Z') return false;
  }
  if (!ficha.ciudad.empty() && !es_nombre_valido(ficha.ciudad)) return false;
  const std::uint8_t nivel = static_cast<std::uint8_t>(ficha.nivel);
  if (nivel > 3) return false;
  if (ficha.canales.size() > kMaximoCanalesEnFicha) return false;
  for (const CanalDeFicha& canal : ficha.canales) if (!es_nombre_valido(canal.nombre)) return false;
  if (!ficha.reglas.empty()) {
    if (ficha.reglas.size() > kMaximoBytesReglas || !es_chat_valido(ficha.reglas) ||
        cantidad_de_letras(ficha.reglas) > kMaximoLetrasReglas) return false;
  }
  return true;
}

void escribir_pais(Escritor& escritor, const std::string& pais) {
  if (pais.empty()) { escritor.escribir_u8(0); escritor.escribir_u8(0); return; }
  if (pais.size() != 2 || pais[0] < 'A' || pais[0] > 'Z' || pais[1] < 'A' || pais[1] > 'Z') {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(pais[0]));
  escritor.escribir_u8(static_cast<std::uint8_t>(pais[1]));
}

void leer_pais(Lector& lector, std::string& pais) {
  const auto bytes = lector.leer_bytes(2);
  if (!lector.ok()) return;
  const std::uint8_t primero = bytes[0];
  const std::uint8_t segundo = bytes[1];
  if (primero == 0 && segundo == 0) { pais.clear(); return; }
  if (primero < 'A' || primero > 'Z' || segundo < 'A' || segundo > 'Z') { lector.marcar_error(); return; }
  pais.clear();
  pais.push_back(static_cast<char>(primero));
  pais.push_back(static_cast<char>(segundo));
}

void escribir_etiquetas(Escritor& escritor, const std::vector<std::string>& etiquetas) {
  if (etiquetas.size() > kMaximoEtiquetas) { escritor.marcar_error(); return; }
  for (const std::string& etiqueta : etiquetas) if (etiqueta.empty()) { escritor.marcar_error(); return; }
  escritor.escribir_u8(static_cast<std::uint8_t>(etiquetas.size()));
  for (const std::string& etiqueta : etiquetas) escritor.escribir_texto(etiqueta, kMaximoBytesEtiqueta);
}

void leer_etiquetas(Lector& lector, std::vector<std::string>& etiquetas) {
  const std::uint8_t n = lector.leer_u8();
  if (!lector.ok()) return;
  if (static_cast<std::size_t>(n) > kMaximoEtiquetas) { lector.marcar_error(); return; }
  etiquetas.clear();
  for (std::uint8_t i = 0; i < n; ++i) {
    std::string etiqueta = lector.leer_texto(kMaximoBytesEtiqueta);
    if (!lector.ok()) return;
    if (etiqueta.empty()) { lector.marcar_error(); return; }
    etiquetas.push_back(etiqueta);
  }
}

void escribir_ficha(Escritor& escritor, const Ficha& ficha) {
  if (!es_ficha_valida(ficha)) { escritor.marcar_error(); return; }
  escritor.escribir_texto(ficha.nombre, kMaximoBytesNombre);
  escritor.escribir_texto(ficha.descripcion, kMaximoBytesDescripcion);
  escritor.escribir_u8(static_cast<std::uint8_t>(ficha.categoria));
  escribir_etiquetas(escritor, ficha.etiquetas);
  escribir_pais(escritor, ficha.pais);
  escritor.escribir_texto(ficha.ciudad, kMaximoBytesNombre);
  escritor.escribir_u16(ficha.personas);
  escritor.escribir_u16(ficha.tope);
  const std::uint8_t acceso = static_cast<std::uint8_t>((ficha.con_contrasena ? 1 : 0) | (ficha.solo_con_invitacion ? 2 : 0));
  escritor.escribir_u8(acceso);
  escritor.escribir_u8(static_cast<std::uint8_t>(ficha.nivel));
  escritor.escribir_u8(static_cast<std::uint8_t>(ficha.canales.size()));
  for (const CanalDeFicha& canal : ficha.canales) {
    escritor.escribir_texto(canal.nombre, kMaximoBytesNombre);
    escritor.escribir_u16(canal.personas);
  }
  escritor.escribir_texto(ficha.reglas, kMaximoBytesReglas);
}

void leer_ficha(Lector& lector, Ficha& ficha) {
  ficha.nombre = lector.leer_texto(kMaximoBytesNombre);
  if (!lector.ok()) return;
  ficha.descripcion = lector.leer_texto(kMaximoBytesDescripcion);
  if (!lector.ok()) return;
  const std::uint8_t categoria = lector.leer_u8();
  if (!lector.ok()) return;
  if (categoria < 1 || categoria > 6) { lector.marcar_error(); return; }
  ficha.categoria = static_cast<Categoria>(categoria);
  leer_etiquetas(lector, ficha.etiquetas);
  if (!lector.ok()) return;
  leer_pais(lector, ficha.pais);
  if (!lector.ok()) return;
  ficha.ciudad = lector.leer_texto(kMaximoBytesNombre);
  if (!lector.ok()) return;
  ficha.personas = lector.leer_u16();
  if (!lector.ok()) return;
  ficha.tope = lector.leer_u16();
  if (!lector.ok()) return;
  const std::uint8_t acceso = lector.leer_u8();
  if (!lector.ok()) return;
  if (acceso > 3) { lector.marcar_error(); return; }
  ficha.con_contrasena = (acceso & 1) != 0;
  ficha.solo_con_invitacion = (acceso & 2) != 0;
  const std::uint8_t nivel = lector.leer_u8();
  if (!lector.ok()) return;
  if (nivel > 3) { lector.marcar_error(); return; }
  ficha.nivel = static_cast<Nivel>(nivel);
  const std::uint8_t cantidad = lector.leer_u8();
  if (!lector.ok()) return;
  if (static_cast<std::size_t>(cantidad) > kMaximoCanalesEnFicha) { lector.marcar_error(); return; }
  ficha.canales.clear();
  for (std::uint8_t i = 0; i < cantidad; ++i) {
    CanalDeFicha canal;
    canal.nombre = lector.leer_texto(kMaximoBytesNombre);
    if (!lector.ok()) return;
    canal.personas = lector.leer_u16();
    if (!lector.ok()) return;
    ficha.canales.push_back(canal);
  }
  ficha.reglas = lector.leer_texto(kMaximoBytesReglas);
  if (!lector.ok()) return;
  if (!es_ficha_valida(ficha)) lector.marcar_error();
}

}
