#include "directory/arranque_directorio.h"

#include "common/protocol/caminos.h"
#include "common/utf.h"
#include "common/version.h"
#include "relay/consola.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include <gsl/gsl>

namespace ventrik::directorio {

int arrancar(Directorio& el_directorio, const OpcionesDirectorio& opciones, const std::wstring& carpeta, HANDLE evento,
             Idioma idioma, const servidor::Registro::Escribir& escribir) {
  const auto texto = [idioma](ventrik::Clave clave) { return std::string(ventrik::texto(idioma, clave)); };
  if (!el_directorio.escuchar()) {
    escribir(texto(Clave::directorio_error_puerto) + " " + std::to_string(opciones.escuchar.puerto));
    return 1;
  }
  escribir(texto(Clave::directorio_titulo) + " " + ventrik::a_texto(ventrik::kVersionPrograma));
  escribir(texto(Clave::directorio_carpeta) + " " + ventrik::a_utf8(carpeta));
  escribir(texto(Clave::directorio_enlace));
  escribir("    " + protocolo::armar_enlace(protocolo::EnlaceDeDirectorio{
                       relay::camino_del_enlace(opciones.direccion_publica, el_directorio.puerto()),
                       el_directorio.huella().bytes()}));
  if (opciones.direccion_publica.empty()) {
    escribir(texto(Clave::directorio_enlace_solo_local));
  }
  escribir(texto(Clave::directorio_huella));
  escribir("    " + el_directorio.huella().a_texto());
  escribir(texto(Clave::directorio_topes) + " " + std::to_string(opciones.fichas) + ", " +
           std::to_string(opciones.fichas_por_ip) + ", " + std::to_string(opciones.fichas_por_relay));
  HANDLE espera = nullptr;
  const auto soltar_espera = gsl::finally([&espera] {
    if (espera != nullptr) {
      UnregisterWaitEx(espera, INVALID_HANDLE_VALUE);
    }
  });
  if (!relay::atender_cierre(evento, espera, &el_directorio.despertador())) {
    escribir(texto(Clave::directorio_error_evento));
    return 1;
  }
  const auto soltar = gsl::finally([] { relay::soltar_cierre(); });
  escribir(texto(Clave::directorio_salir));
  std::shared_ptr<ColaDeConsola> consola;
  if (!opciones.sin_consola) {
    consola = empezar_consola(el_directorio.despertador(), idioma);
  }
  const auto soltar_consola = gsl::finally([&consola] {
    if (consola) {
      consola->cerrar();
    }
  });
  if (consola) {
    relay::escribir_linea(texto(Clave::directorio_consola_ayuda));
    el_directorio.poner_consola(consola);
  }
  el_directorio.correr(relay::sigue_andando());
  return 0;
}

}
