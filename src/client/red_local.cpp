#include "client/red_local.h"
#include <windows.h>
#include <algorithm>
#include <utility>
#include "common/texto.h"
#include "common/textos.h"

namespace ventrik::cliente {

namespace {

std::wstring forma(std::string_view nombre) {
  if (nombre.empty()) {
    return {};
  }
  const std::wstring texto = nombre_para_comparar(nombre);
  if (texto.empty()) {
    return {};
  }
  std::vector<WORD> tipos(texto.size());
  if (GetStringTypeW(CT_CTYPE1, texto.data(), static_cast<int>(texto.size()), tipos.data()) == 0) {
    return {};
  }
  std::wstring limpia;
  for (std::size_t i = 0; i < texto.size(); ++i) {
    if ((tipos[i] & (C1_ALPHA | C1_DIGIT)) != 0) {
      limpia.push_back(texto[i]);
    }
  }
  return limpia;
}

}

std::vector<red::Direccion> destinos_de_busqueda(const std::vector<red::Placa>& placas, std::uint16_t puerto) {
  std::vector<red::Direccion> destinos = {red::Direccion{0xFFFFFFFFu, puerto}};
  for (const auto& placa : placas) {
    for (const auto& ip : placa.ips) {
      if (!red::es_de_red_local(red::normalizada(ip.red.direccion))) {
        continue;
      }
      const auto destino = red::difusion(ip.red, puerto);
      if (destino.has_value() &&
          std::find(destinos.begin(), destinos.end(), *destino) == destinos.end() &&
          destinos.size() < kMaximoDestinosDeBusqueda) {
        destinos.push_back(*destino);
      }
    }
  }
  return destinos;
}

std::optional<Encontrado> interpretar(gsl::span<const std::uint8_t> datos, const red::Direccion& origen,
                                      const NumeroDeBusqueda& numero, std::uint32_t ping_ms) {
  const red::Direccion desde = red::normalizada(origen);
  if (!red::es_de_red_local(desde)) {
    return std::nullopt;
  }
  const auto respuesta = protocolo::leer_respuesta(datos);
  if (!respuesta.has_value() || respuesta->numero != numero) {
    return std::nullopt;
  }
  Encontrado encontrado;
  encontrado.direccion = desde;
  encontrado.direccion.puerto = respuesta->puerto;
  encontrado.huella = respuesta->huella;
  encontrado.nombre = respuesta->nombre;
  encontrado.personas = respuesta->personas;
  encontrado.tope = respuesta->tope;
  encontrado.con_contrasena = respuesta->con_contrasena;
  encontrado.solo_con_invitacion = respuesta->solo_con_invitacion;
  encontrado.ping_ms = ping_ms;
  return encontrado;
}

void sumar(std::vector<Encontrado>& lista, Encontrado nuevo) {
  const auto it = std::find_if(lista.begin(), lista.end(), [&nuevo](const Encontrado& uno) {
    return uno.direccion == nuevo.direccion &&
           (!nuevo.huella || !uno.huella || *uno.huella == *nuevo.huella);
  });
  if (it != lista.end()) {
    if (!it->huella && nuevo.huella) {
      *it = std::move(nuevo);
    }
    return;
  }
  if (lista.size() < kMaximoEncontrados) {
    lista.push_back(std::move(nuevo));
  }
}

void marcar(std::vector<Encontrado>& lista, const std::vector<ServidorGuardado>& guardados) {
  std::vector<std::wstring> de_fabrica;
  for (std::size_t i = 0; i < cantidad_idiomas(); ++i) {
    de_fabrica.push_back(forma(texto(Idioma{i}, Clave::servidor_nombre_de_fabrica)));
  }
  std::vector<std::wstring> de_guardados;
  de_guardados.reserve(guardados.size());
  for (const auto& guardado : guardados) {
    std::wstring nombre = forma(guardado.nombre_servidor);
    if (std::find(de_fabrica.begin(), de_fabrica.end(), nombre) != de_fabrica.end()) {
      nombre.clear();
    }
    de_guardados.push_back(std::move(nombre));
  }
  std::vector<std::wstring> de_lista;
  de_lista.reserve(lista.size());
  for (const auto& uno : lista) {
    de_lista.push_back(uno.huella ? forma(uno.nombre) : std::wstring());
  }
  for (std::size_t i = 0; i < lista.size(); ++i) {
    auto& uno = lista[i];
    uno.parece_falso = false;
    uno.nombre_repetido = false;
    uno.huella_nueva = false;
    if (!uno.huella) {
      continue;
    }
    const auto& huella = *uno.huella;
    const std::wstring& nombre = de_lista[i];
    uno.huella_nueva = std::none_of(guardados.begin(), guardados.end(),
                                    [&huella](const ServidorGuardado& guardado) { return conoce_huella(guardado, huella); });
    for (std::size_t j = 0; j < guardados.size(); ++j) {
      if (!conoce_huella(guardados[j], huella) &&
          (uno.direccion == guardados[j].direccion || (!nombre.empty() && de_guardados[j] == nombre))) {
        uno.parece_falso = true;
        break;
      }
    }
    if (!nombre.empty()) {
      for (std::size_t j = 0; j < lista.size(); ++j) {
        if (lista[j].huella && *lista[j].huella != huella && de_lista[j] == nombre) {
          uno.nombre_repetido = true;
          break;
        }
      }
    }
  }
}

std::vector<red::Direccion> direcciones_por_puerto(const std::vector<red::Placa>& placas) {
  std::vector<red::Direccion> ips;
  for (int turno = 0; turno < 3; ++turno) {
    for (const auto& placa : placas) {
      const int de_la_placa = placa.de_salida ? 0 : placa.tipo == red::TipoDePlaca::comun ? 1 : 2;
      if (de_la_placa != turno) {
        continue;
      }
      for (const auto& ip : placa.ips) {
        const red::Direccion propia = red::normalizada(ip.red.direccion);
        if (propia.familia != red::Familia::ipv4 || !red::es_de_red_local(propia) || ip.red.prefijo > 30) {
          continue;
        }
        const unsigned prefijo = std::max<unsigned>(ip.red.prefijo, 24);
        const std::uint32_t mascara = 0xFFFFFFFFu << (32 - prefijo);
        const std::uint32_t primera = (propia.ipv4 & mascara) + 1;
        const std::uint32_t ultima = (propia.ipv4 | ~mascara) - 1;
        for (std::uint32_t valor = primera; valor <= ultima && ips.size() < kMaximoIpsPorPuerto; ++valor) {
          const red::Direccion candidata{valor, 0};
          if (std::find(ips.begin(), ips.end(), candidata) == ips.end()) {
            ips.push_back(candidata);
          }
        }
      }
    }
  }
  return ips;
}

}
