#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include <gsl/gsl>

#include "common/archivos.h"
#include "common/cifrado/inicio.h"
#include "common/protocol/transferencias.h"
#include "common/tipos_de_archivo.h"
#include "server/almacen.h"
#include "server/archivos.h"

namespace {
using namespace ventrik::protocolo;
using ventrik::servidor::Instante;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

std::unique_ptr<ventrik::cifrado::Inicio> cifrado;
std::wstring carpeta;

void vaciar() {
  for (const std::wstring& sub : {carpeta + ventrik::servidor::kSubcarpetaAnalisis, carpeta}) {
    for (const std::wstring& nombre : ventrik::servidor::disco::nombres_en(sub)) {
      DeleteFileW((sub + L"\\" + nombre).c_str());
    }
  }
}

template <typename Mensaje>
Marco marco_de(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  return Marco{static_cast<std::uint16_t>(Mensaje::kTipo), std::move(escritor).soltar()};
}

void revisar_cabecera_y_datos(gsl::span<const std::uint8_t> entrada) {
  if (entrada.size() >= ventrik::servidor::kBytesCabeceraAlmacen) {
    if (const auto cabecera = ventrik::servidor::leer_cabecera(entrada.first(ventrik::servidor::kBytesCabeceraAlmacen))) {
      const auto otra_vez = ventrik::servidor::armar_cabecera(*cabecera);
      exigir(std::equal(otra_vez.begin(), otra_vez.end(), entrada.begin()));
      exigir(cabecera->tamano >= 1 && cabecera->tamano <= kMaximoTamanoArchivo);
    }
  }
  if (const auto datos = ventrik::servidor::leer_datos(entrada)) {
    exigir(ventrik::tipos::es_nombre_de_archivo_valido(datos->nombre));
    const auto armados = ventrik::servidor::armar_datos(*datos);
    exigir(armados.size() == entrada.size() && std::equal(armados.begin(), armados.end(), entrada.begin()));
  }
}
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
  cifrado = std::make_unique<ventrik::cifrado::Inicio>();
  exigir(cifrado->ok());
  wchar_t temporal[MAX_PATH] = {};
  exigir(GetTempPathW(MAX_PATH, temporal) > 0);
  carpeta = std::wstring(temporal) + L"ventrik_fuzz_archivos_" + std::to_wstring(GetCurrentProcessId());
  exigir(ventrik::crear_carpetas(carpeta));
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  auto entrada = gsl::make_span(datos, largo);
  revisar_cabecera_y_datos(entrada);
  if (entrada.empty()) {
    return 0;
  }
  std::uint64_t reloj_ms = 1000000;
  std::vector<ventrik::servidor::NovedadDeArchivos> novedades;
  ventrik::servidor::OpcionesArchivos opciones;
  opciones.carpeta = carpeta;
  opciones.maximo_salida = 256 * 1024;
  opciones.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
    libre = 100ull << 30;
    total = 1000ull << 30;
    return true;
  };
  ventrik::servidor::EntornoDeArchivos entorno;
  entorno.pedir_a_la_base = [](ventrik::servidor::ServicioBase::Trabajo) { return true; };
  entorno.avisar = [&novedades](ventrik::servidor::NovedadDeArchivos novedad) { novedades.push_back(std::move(novedad)); };
  entorno.ahora_ms = [&reloj_ms] { return reloj_ms; };
  {
    ventrik::servidor::Puesto puesto(opciones, entorno);
    ventrik::servidor::ReglasDeArchivos reglas;
    reglas.cifrar = (entrada[0] & 1) != 0;
    reglas.config.tamano = 0;
    reglas.config.velocidad = static_cast<std::uint8_t>((entrada[0] >> 1) % kVelocidades.size());
    std::optional<ventrik::cifrado::Boveda> maestra;
    if (reglas.cifrar) {
      maestra.emplace(ventrik::cifrado::Secreto(ventrik::cifrado::kBytesBoveda));
    }
    ventrik::servidor::Canal charla;
    charla.id = 7;
    charla.nombre = "charla";
    charla.tipo = TipoCanal::texto;
    exigir(puesto.arrancar({}, std::move(maestra), reglas, {charla}, reloj_ms));
    Instante ahora = Instante{} + std::chrono::seconds(1000);
    ventrik::servidor::ClaveDeUsuario clave{};
    clave[0] = 4;
    exigir(puesto.abrir(1, 10, clave, ventrik::servidor::ip_de_tope(ventrik::red::Direccion{0x0A000001, 0}), ventrik::servidor::PermisoDeArchivos{}, ahora));
    entrada = entrada.subspan(1);
    std::optional<IdArchivo> ultimo;
    while (entrada.size() >= 3 && !puesto.hay_que_cerrar(1)) {
      const std::uint8_t control = entrada[0];
      const std::size_t cuanto =
          std::min<std::size_t>(static_cast<std::size_t>(entrada[1]) * 16u + (entrada[2] & 0x0Fu), entrada.size() - 3);
      const auto cuerpo = entrada.subspan(3, cuanto);
      const std::uint16_t tipo = static_cast<std::uint16_t>(80 + (entrada[2] >> 4));
      if ((control & 0x80) == 0) {
        puesto.atender(1, Marco{tipo, std::vector<std::uint8_t>(cuerpo.begin(), cuerpo.end())}, ahora);
      } else if (tipo == static_cast<std::uint16_t>(TipoMensaje::subir) && !cuerpo.empty()) {
        Subir subir;
        subir.transferencia = control & 3u;
        subir.canal = (control & 4) != 0 ? 7 : 8;
        subir.nombre = "f" + std::to_string(cuerpo.size()) + ".bin";
        subir.tamano = cuerpo.size();
        ventrik::servidor::Huella huella;
        huella.sumar(cuerpo);
        subir.huella = huella.terminar();
        puesto.atender(1, marco_de(subir), ahora);
      } else if (tipo == static_cast<std::uint16_t>(TipoMensaje::pedazo) && !cuerpo.empty()) {
        Pedazo pedazo;
        pedazo.transferencia = control & 3u;
        pedazo.datos.assign(cuerpo.begin(), cuerpo.end());
        puesto.atender(1, marco_de(pedazo), ahora);
      } else if (tipo == static_cast<std::uint16_t>(TipoMensaje::bajar) && ultimo) {
        puesto.atender(1, marco_de(Bajar{control & 3u, *ultimo, 0}), ahora);
      } else {
        puesto.atender(1, marco_de(RecibidoHasta{control & 3u, cuerpo.size()}), ahora);
      }
      if ((control & 0x40) != 0) {
        puesto.producir(1, ahora);
      }
      if ((control & 0x20) != 0) {
        ahora += std::chrono::milliseconds(static_cast<int>(control) * 50);
        reloj_ms += static_cast<std::uint64_t>(control) * 50;
        puesto.revisar(ahora);
      }
      if (std::vector<std::uint8_t>* salida = puesto.salida(1)) {
        exigir(salida->size() <= opciones.maximo_salida);
        Ensamblador ensamblador;
        gsl::span<const std::uint8_t> pendiente(*salida);
        while (auto marco = ensamblador.siguiente(pendiente)) {
          exigir(es_de_archivos_del_servidor(marco->tipo));
          if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::terminada)) {
            const auto terminada = leer_mensaje<Terminada>(marco->cuerpo);
            exigir(terminada.has_value());
            ultimo = terminada->archivo;
          }
        }
        exigir(!ensamblador.error() && pendiente.empty());
        salida->clear();
      }
      for (const auto& novedad : std::exchange(novedades, {})) {
        if (const auto* listo = std::get_if<ventrik::servidor::ParaPublicar>(&novedad)) {
          puesto.publicado(listo->id, (control & 1) != 0);
        }
      }
      exigir(puesto.transferencias() <= opciones.subidas_por_persona + opciones.bajadas_por_persona);
      entrada = entrada.subspan(3 + cuanto);
    }
    puesto.cerrar(1);
  }
  vaciar();
  return 0;
}
