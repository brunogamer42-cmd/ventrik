#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include <gsl/gsl>

#include "client/guardados.h"
#include "client/lista_de_relays.h"

namespace {

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  const gsl::span<const std::uint8_t> entrada(datos, largo);
  ventrik::cliente::Guardados guardados;
  if (ventrik::cliente::leer_guardados(entrada, guardados) != ventrik::cliente::LecturaGuardados::leidos) {
    exigir(guardados.servidores.empty() && guardados.nombre.empty() && guardados.tecla_hablar == 0 &&
           !guardados.por_voz && guardados.sensibilidad == ventrik::cliente::kSensibilidadPorDefecto &&
           guardados.silencio == 0 && guardados.volumen_microfono == ventrik::cliente::kVolumenPorDefecto &&
           guardados.volumen_salida == ventrik::cliente::kVolumenPorDefecto && guardados.ajustes.empty() &&
           guardados.bajadas.empty() && guardados.relays.empty() && guardados.directorios.empty());
    return 0;
  }
  const std::vector<std::uint8_t> armado = ventrik::cliente::armar_guardados(guardados);
  exigir(guardados.relays.size() <= ventrik::protocolo::kMaximoRelays);
  exigir(guardados.directorios.size() <= ventrik::protocolo::kMaximoDirectoriosAgregados);
  if (entrada[4] != 14) {
    ventrik::cliente::Guardados de_nuevo;
    exigir(ventrik::cliente::leer_guardados(armado, de_nuevo) == ventrik::cliente::LecturaGuardados::leidos &&
           ventrik::cliente::armar_guardados(de_nuevo) == armado);
  } else {
    exigir(armado.size() == largo && std::equal(armado.begin(), armado.end(), entrada.begin()));
  }
  for (std::size_t lugar = 0; lugar < ventrik::protocolo::kLugaresDeSusurro; ++lugar) {
    ventrik::cliente::Guardados copia = guardados;
    ventrik::cliente::poner_susurro(copia, lugar, ventrik::cliente::susurro_de(guardados, lugar));
    exigir(ventrik::cliente::armar_guardados(copia) == armado);
  }
  for (const auto& servidor : guardados.servidores) {
    auto copia = guardados;
    const auto suyas = ventrik::cliente::a_medias_de(guardados, servidor);
    for (const auto& una : suyas) {
      exigir(una.servidor == servidor.direccion);
    }
    ventrik::cliente::poner_a_medias(copia, servidor, suyas);
    exigir(copia.a_medias.size() <= ventrik::cliente::kMaximoSubidasAMedias + ventrik::cliente::kMaximoBajadasAMedias);
    const bool sin_huella = servidor.huella == ventrik::cifrado::Huella::Bytes{};
    exigir(ventrik::cliente::a_medias_de(copia, servidor).size() == (sin_huella ? 0 : suyas.size()));
    exigir(!ventrik::cliente::armar_guardados(copia).empty());
  }
  {
    auto copia = guardados;
    for (const auto& bajada : guardados.bajadas) {
      exigir(ventrik::cliente::es_valida(bajada));
      for (const auto& servidor : guardados.servidores) {
        if (!(servidor.direccion == bajada.servidor)) {
          continue;
        }
        const auto* hallada = ventrik::cliente::bajada_de(copia, servidor, bajada.archivo);
        exigir(hallada == nullptr || hallada->archivo == bajada.archivo);
        ventrik::cliente::recordar_bajada(copia, servidor, bajada);
        exigir(copia.bajadas.size() <= ventrik::cliente::kMaximoBajadasRecordadas);
      }
    }
    exigir(!ventrik::cliente::armar_guardados(copia).empty());
    for (const auto& bajada : guardados.bajadas) {
      for (const auto& servidor : guardados.servidores) {
        ventrik::cliente::olvidar_bajada(copia, servidor, bajada.archivo);
        exigir(ventrik::cliente::bajada_de(copia, servidor, bajada.archivo) == nullptr);
      }
    }
    exigir(!ventrik::cliente::armar_guardados(copia).empty());
  }
  {
    auto copia = guardados;
    const auto opciones = ventrik::cliente::opciones_de_invitar(guardados);
    exigir(ventrik::protocolo::es_opciones_de_invitacion_validas(opciones) && !opciones.un_solo_uso);
    ventrik::cliente::recordar_opciones_de_invitar(copia, opciones);
    const auto de_nuevo = ventrik::cliente::opciones_de_invitar(copia);
    exigir(de_nuevo.vence == opciones.vence && de_nuevo.usos == opciones.usos &&
           de_nuevo.sin_contrasena == opciones.sin_contrasena && de_nuevo.temporal == opciones.temporal &&
           !ventrik::cliente::recordar_opciones_de_invitar(copia, opciones));
  }
  {
    auto copia = guardados;
    for (const auto& relay : guardados.relays) {
      exigir(ventrik::cliente::agregar_relay(copia, relay) == ventrik::cliente::AgregarRelay::repetido);
    }
    for (const auto& relay : guardados.relays) {
      while (ventrik::cliente::quitar_relay(copia, relay.huella)) {
      }
    }
    exigir(copia.relays.empty());
    for (const auto& relay : guardados.relays) {
      exigir(ventrik::cliente::agregar_relay(copia, relay) != ventrik::cliente::AgregarRelay::lleno);
      exigir(copia.relays.size() <= ventrik::protocolo::kMaximoRelays);
    }
    ventrik::cliente::Guardados de_nuevo;
    exigir(ventrik::cliente::leer_guardados(ventrik::cliente::armar_guardados(copia), de_nuevo) ==
               ventrik::cliente::LecturaGuardados::leidos &&
           de_nuevo.relays.size() == copia.relays.size());
  }
  for (auto& servidor : guardados.servidores) {
    ventrik::cliente::cambiar_huella(
        servidor, {ventrik::cifrado::Huella(servidor.huella), ventrik::cliente::huellas_atras(servidor)});
    exigir(servidor.atras.size() <= ventrik::cliente::kMaximoHuellasAtras);
  }
  exigir(!ventrik::cliente::armar_guardados(guardados).empty());
  ventrik::cliente::recordar(guardados, ventrik::cliente::ServidorGuardado{{1, 1}, {}, "x", 0, {}, 0});
  exigir(!ventrik::cliente::armar_guardados(guardados).empty());
  return 0;
}
