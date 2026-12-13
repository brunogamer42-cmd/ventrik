#include "client/reportes.h"
#include "common/protocol/pedidos.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ventrik::cliente {

namespace {

std::optional<std::vector<std::uint8_t>> cuerpo_de(
    const protocolo::DirectorioMandarReporte& reporte) {
  protocolo::Escritor escritor;
  protocolo::escribir(escritor, reporte);
  if (!escritor.ok()) {
    return std::nullopt;
  }
  const std::vector<std::uint8_t> primeros = escritor.datos();
  const auto leido = protocolo::leer_mensaje<protocolo::DirectorioMandarReporte>(primeros);
  if (!leido.has_value()) {
    return std::nullopt;
  }
  protocolo::Escritor segundo;
  protocolo::escribir(segundo, *leido);
  if (!segundo.ok() || segundo.datos() != primeros) {
    return std::nullopt;
  }
  return primeros;
}

}

std::optional<protocolo::DirectorioMandarReporte> armar_reporte(
    const FormularioDeReporte& formulario, const protocolo::DatosTecnicos& datos,
    Idioma idioma, const Secreto& secreto) {
  const std::string texto = texto_del_reporte(formulario, idioma);
  if (texto.empty()) {
    return std::nullopt;
  }
  protocolo::DirectorioMandarReporte reporte;
  reporte.secreto = secreto;
  reporte.prueba_de_trabajo = 0;
  reporte.tipo = formulario.tipo;
  reporte.despues_de_un_cierre = formulario.despues_de_un_cierre;
  reporte.texto = texto;
  if (formulario.datos) {
    reporte.datos = datos;
  }
  reporte.contacto = sacar_invisibles(formulario.contacto, false, protocolo::kMaximoBytesContacto);
  if (!cuerpo_de(reporte).has_value()) {
    return std::nullopt;
  }
  return reporte;
}

std::optional<ReporteGuardado> guardar_como_pendiente(
    const protocolo::DirectorioMandarReporte& reporte, std::uint64_t ahora_ms) {
  protocolo::DirectorioMandarReporte copia = reporte;
  copia.prueba_de_trabajo = 0;
  const auto cuerpo = cuerpo_de(copia);
  if (!cuerpo.has_value()) {
    return std::nullopt;
  }
  ReporteGuardado guardado;
  guardado.estado = EstadoLocalDeReporte::pendiente;
  guardado.secreto = copia.secreto;
  guardado.tipo = copia.tipo;
  guardado.creado_ms = ahora_ms;
  guardado.cuerpo = *cuerpo;
  return guardado;
}

}
