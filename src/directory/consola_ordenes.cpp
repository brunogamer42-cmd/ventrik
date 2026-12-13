#include "directory/buzon.h"

#include "common/protocol/directorio_reportes.h"

#include <algorithm>
#include <chrono>
#include <string>

namespace ventrik::directorio {

namespace {

std::uint64_t ahora_pared_ms() {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

std::string preparar(std::string_view linea) {
  std::string salida;
  const size_t inicio = linea.find_first_not_of(" \t");
  if (inicio == std::string_view::npos) return salida;
  const size_t fin = linea.find_last_not_of(" \t");
  linea = linea.substr(inicio, fin - inicio + 1);
  for (char c : linea) salida.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c);
  return salida;
}

std::optional<std::uint32_t> leer_numero(std::string_view parte, bool permite_r) {
  if (parte.size() > 2 && parte[0] == 'r' && parte[1] == '-') {
    if (!permite_r) return std::nullopt;
    parte.remove_prefix(2);
  }
  if (parte.empty() || parte.size() > 9) return std::nullopt;
  std::uint32_t valor = 0;
  for (char c : parte) {
    if (c < '0' || c > '9') return std::nullopt;
    valor = valor * 10 + static_cast<std::uint32_t>(c - '0');
  }
  if (valor == 0) return std::nullopt;
  return valor;
}
}

OrdenDeConsola leer_orden(std::string_view linea, Idioma idioma) {
  OrdenDeConsola orden;
  if (linea.size() > kMaximoLargoDeOrden) return orden;
  std::string limpia = preparar(linea);
  std::string_view resto = limpia;
  const size_t espacio = resto.find(' ');
  std::string_view principal = resto.substr(0, espacio);
  resto = espacio == std::string_view::npos ? std::string_view{} : resto.substr(espacio + 1);
  const size_t inicio_resto = resto.find_first_not_of(" \t");
  resto = inicio_resto == std::string_view::npos ? std::string_view{} : resto.substr(inicio_resto);
  auto igual_a = [&](Clave clave) {
    return principal == texto(idioma, clave) || principal == texto(elegir_idioma("en"), clave) ||
           principal == texto(elegir_idioma("es"), clave);
  };
  auto uno = [&](OrdenDeConsola::Que que) {
    auto numero = leer_numero(resto, true);
    if (numero) {
      orden.que = que;
      orden.desde = *numero;
      orden.hasta = *numero;
    }
    return orden;
  };
  if (igual_a(Clave::directorio_orden_lista)) {
    if (resto.empty()) orden.que = OrdenDeConsola::Que::lista;
    return orden;
  }
  if (igual_a(Clave::directorio_orden_ayuda)) {
    if (resto.empty()) orden.que = OrdenDeConsola::Que::ayuda;
    return orden;
  }
  if (igual_a(Clave::directorio_orden_ver)) return uno(OrdenDeConsola::Que::ver);
  if (igual_a(Clave::directorio_orden_resuelto)) {
    const size_t guion = resto.find('-');
    if (guion != std::string_view::npos && guion != 0 && guion + 1 != resto.size() &&
        resto.find('-', guion + 1) == std::string_view::npos) {
      auto desde = leer_numero(resto.substr(0, guion), false);
      auto hasta = leer_numero(resto.substr(guion + 1), false);
      if (desde && hasta && *hasta >= *desde && (*hasta - *desde) < kMaximoRangoDeOrden) {
        orden.que = OrdenDeConsola::Que::resuelto;
        orden.desde = *desde;
        orden.hasta = *hasta;
      }
      return orden;
    }
    return uno(OrdenDeConsola::Que::resuelto);
  }
  return orden;
}

void ejecutar_orden(const OrdenDeConsola& orden, BaseDirectorio& base, Idioma idioma, std::uint64_t ahora_ms,
                    const Mostrar& mostrar) {
  switch (orden.que) {
    case OrdenDeConsola::Que::lista: {
      const std::size_t total = base.reportes_abiertos();
      if (total == 0) mostrar(texto(idioma, Clave::directorio_consola_ninguno));
      else {
        const std::size_t mostrados = std::min(total, kMaximoLineasDeLista);
        mostrar(con_datos(texto(idioma, Clave::directorio_consola_abiertos),
                          {std::to_string(total), std::to_string(mostrados)}));
        for (const auto& fila : base.ultimos_abiertos(kMaximoLineasDeLista)) mostrar(linea_de_lista(fila, idioma));
      }
      break;
    }
    case OrdenDeConsola::Que::ver: {
      const auto fila = base.reporte(orden.desde);
      if (!fila) {
        mostrar(con_datos(texto(idioma, Clave::directorio_consola_no_esta),
                          {protocolo::nombre_de_reporte(orden.desde)}));
      } else {
        mostrar_reporte(*fila, idioma, mostrar);
        base.marcar_reportes(orden.desde, orden.hasta, protocolo::EstadoDeReporte::visto, ahora_ms);
      }
      break;
    }
    case OrdenDeConsola::Que::resuelto: {
      const std::size_t cantidad =
          base.marcar_reportes(orden.desde, orden.hasta, protocolo::EstadoDeReporte::resuelto, ahora_ms);
      mostrar(con_datos(texto(idioma, Clave::directorio_consola_marcados), {std::to_string(cantidad)}));
      break;
    }
    case OrdenDeConsola::Que::ayuda:
      mostrar(texto(idioma, Clave::directorio_consola_ayuda));
      break;
    default:
      mostrar(texto(idioma, Clave::directorio_consola_no_entiendo));
      break;
  }
}

void atender_consola(ColaDeConsola& cola, Buzon& buzon, BaseDirectorio* base, const Mostrar& mostrar) {
  auto lineas = cola.tomar();
  Idioma idioma = cola.idioma();
  if (base != nullptr) {
    std::uint64_t ahora = ahora_pared_ms();
    for (const auto& linea : lineas) {
      ejecutar_orden(leer_orden(linea, idioma), *base, idioma, ahora, mostrar);
    }
  }
  std::size_t cantidad = buzon.soltar_recibidos();
  if (cantidad > 0) {
    mostrar(con_datos(texto(idioma, Clave::directorio_consola_llegaron), {std::to_string(cantidad)}));
  }
}
}
