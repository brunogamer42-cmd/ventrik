#include "common/protocol/directorio_reportes.h"
#include <algorithm>
#include "common/texto.h"

namespace ventrik::protocolo {
namespace {

bool texto_valido(std::string_view texto) { return !texto.empty() && texto.size() <= kMaximoBytesTextoDeReporte && ventrik::es_chat_valido(texto) && std::any_of(texto.begin(), texto.end(), [](char car) { return car != '\n'; }); }

bool tipo_valido(std::uint8_t tipo) { return tipo == static_cast<std::uint8_t>(TipoDeReporte::algo_anda_mal) || tipo == static_cast<std::uint8_t>(TipoDeReporte::tengo_una_idea); }

bool compilacion_valida(std::uint8_t compilacion) { return compilacion == static_cast<std::uint8_t>(Compilacion::moderna) || compilacion == static_cast<std::uint8_t>(Compilacion::clasica); }

bool registro_valido(std::string_view registro) {
  std::size_t saltos = static_cast<std::size_t>(std::count(registro.begin(), registro.end(), '\n'));
  std::size_t lineas = registro.empty() ? std::size_t{0} : saltos + std::size_t{1};
  if (lineas > kMaximoLineasRegistro) return false;
  std::size_t inicio = 0;
  while (inicio <= registro.size()) {
    std::size_t fin = registro.find('\n', inicio);
    if (fin == std::string_view::npos) fin = registro.size();
    if (!ventrik::solo_caracteres_visibles(registro.substr(inicio, fin - inicio))) return false;
    if (fin == registro.size()) break;
    inicio = fin + std::size_t{1};
  }
  return true;
}

bool datos_validos(const DatosTecnicos& datos) {
  return compilacion_valida(static_cast<std::uint8_t>(datos.compilacion)) && datos.windows.size() <= kMaximoBytesDatoTecnico && datos.procesador.size() <= kMaximoBytesDatoTecnico && datos.registro.size() <= kMaximoBytesRegistro && ventrik::solo_caracteres_visibles(std::string_view(datos.windows)) && ventrik::solo_caracteres_visibles(std::string_view(datos.procesador)) && datos.memoria_mb <= kMaximoMemoriaMb && registro_valido(std::string_view(datos.registro));
}

}

void escribir(Escritor& escritor, const DirectorioMandarReporte& mensaje) {
  const std::uint8_t tipo = static_cast<std::uint8_t>(mensaje.tipo);
  std::uint8_t banderas = 0;
  if (mensaje.despues_de_un_cierre) banderas = static_cast<std::uint8_t>(banderas | 1U);
  if (mensaje.datos.has_value()) banderas = static_cast<std::uint8_t>(banderas | 2U);
  if (!tipo_valido(tipo) || !texto_valido(std::string_view(mensaje.texto)) || (mensaje.datos.has_value() && !datos_validos(*mensaje.datos)) || mensaje.contacto.size() > kMaximoBytesContacto || !ventrik::solo_caracteres_visibles(std::string_view(mensaje.contacto))) { escritor.marcar_error(); return; }
  escritor.escribir_bytes(mensaje.secreto); escritor.escribir_u64(mensaje.prueba_de_trabajo);
  escritor.escribir_u8(tipo); escritor.escribir_u8(banderas);
  escritor.escribir_texto(mensaje.texto, kMaximoBytesTextoDeReporte);
  if (mensaje.datos.has_value()) {
    const DatosTecnicos& datos = *mensaje.datos;
    escritor.escribir_u16(datos.version.mayor); escritor.escribir_u16(datos.version.menor); escritor.escribir_u16(datos.version.parche);
    escritor.escribir_u8(static_cast<std::uint8_t>(datos.compilacion));
    escritor.escribir_texto(datos.windows, kMaximoBytesDatoTecnico);
    escritor.escribir_texto(datos.procesador, kMaximoBytesDatoTecnico);
    escritor.escribir_u32(datos.memoria_mb);
    escritor.escribir_texto(datos.registro, kMaximoBytesRegistro);
  }
  escritor.escribir_texto(mensaje.contacto, kMaximoBytesContacto);
}

void leer(Lector& lector, DirectorioMandarReporte& mensaje) {
  DirectorioMandarReporte salida;
  const gsl::span<const std::uint8_t> secreto = lector.leer_bytes(kBytesSecretoDeReporte);
  if (!lector.ok()) { lector.marcar_error(); return; }
  std::copy(secreto.begin(), secreto.end(), salida.secreto.begin());
  salida.prueba_de_trabajo = lector.leer_u64();
  if (!lector.ok()) { lector.marcar_error(); return; }
  const std::uint8_t tipo = lector.leer_u8(); const std::uint8_t banderas = lector.leer_u8();
  if (!lector.ok() || !tipo_valido(tipo) || banderas > 3) { lector.marcar_error(); return; }
  salida.tipo = static_cast<TipoDeReporte>(tipo); salida.despues_de_un_cierre = (banderas & 1U) != 0U;
  salida.texto = lector.leer_texto(kMaximoBytesTextoDeReporte);
  if (!lector.ok() || !texto_valido(std::string_view(salida.texto))) { lector.marcar_error(); return; }
  if ((banderas & 2U) != 0U) {
    DatosTecnicos datos;
    datos.version.mayor = lector.leer_u16(); datos.version.menor = lector.leer_u16(); datos.version.parche = lector.leer_u16();
    const std::uint8_t compilacion = lector.leer_u8();
    datos.compilacion = static_cast<Compilacion>(compilacion);
    datos.windows = lector.leer_texto(kMaximoBytesDatoTecnico); datos.procesador = lector.leer_texto(kMaximoBytesDatoTecnico);
    datos.memoria_mb = lector.leer_u32();
    datos.registro = lector.leer_texto(kMaximoBytesRegistro);
    if (!lector.ok() || !datos_validos(datos)) { lector.marcar_error(); return; }
    salida.datos = datos;
  }
  salida.contacto = lector.leer_texto(kMaximoBytesContacto);
  if (!lector.ok() || !ventrik::solo_caracteres_visibles(std::string_view(salida.contacto))) { lector.marcar_error(); return; }
  mensaje = salida;
}

void escribir(Escritor& escritor, const DirectorioReporteRecibido& mensaje) {
  if (mensaje.numero == 0) { escritor.marcar_error(); return; }
  escritor.escribir_u32(mensaje.numero);
}

void leer(Lector& lector, DirectorioReporteRecibido& mensaje) {
  DirectorioReporteRecibido salida;
  salida.numero = lector.leer_u32();
  if (!lector.ok() || salida.numero == 0) { lector.marcar_error(); return; }
  mensaje = salida;
}

void escribir(Escritor& escritor, const DirectorioConsultarReportes& mensaje) {
  const std::size_t n = mensaje.secretos.size();
  if (n == 0 || n > kMaximoReportesPorConsulta) { escritor.marcar_error(); return; }
  escritor.escribir_u8(static_cast<std::uint8_t>(n));
  for (const auto& secreto : mensaje.secretos) escritor.escribir_bytes(secreto);
}

void leer(Lector& lector, DirectorioConsultarReportes& mensaje) {
  DirectorioConsultarReportes salida;
  const std::uint8_t n = lector.leer_u8();
  if (!lector.ok() || n == 0 || static_cast<std::size_t>(n) > kMaximoReportesPorConsulta) { lector.marcar_error(); return; }
  for (std::uint8_t i = 0; i < n; ++i) {
    const gsl::span<const std::uint8_t> secreto = lector.leer_bytes(kBytesSecretoDeReporte);
    if (!lector.ok()) { lector.marcar_error(); return; }
    std::array<std::uint8_t, kBytesSecretoDeReporte> destino{};
    std::copy(secreto.begin(), secreto.end(), destino.begin());
    salida.secretos.push_back(destino);
  }
  mensaje = salida;
}

void escribir(Escritor& escritor, const DirectorioEstadoDeReportes& mensaje) {
  const std::size_t n = mensaje.reportes.size();
  if (n == 0 || n > kMaximoReportesPorConsulta) { escritor.marcar_error(); return; }
  escritor.escribir_u8(static_cast<std::uint8_t>(n));
  for (const EstadoDeUnReporte& reporte : mensaje.reportes) {
    const std::uint8_t tipo = static_cast<std::uint8_t>(reporte.tipo);
    const std::uint8_t estado = static_cast<std::uint8_t>(reporte.estado);
    if (reporte.numero == 0 || tipo > 2 || estado > 3) { escritor.marcar_error(); return; }
    escritor.escribir_u32(reporte.numero);
    escritor.escribir_u8(tipo);
    escritor.escribir_u8(estado);
  }
}

void leer(Lector& lector, DirectorioEstadoDeReportes& mensaje) {
  DirectorioEstadoDeReportes salida;
  const std::uint8_t n = lector.leer_u8();
  if (!lector.ok() || n == 0 || static_cast<std::size_t>(n) > kMaximoReportesPorConsulta) { lector.marcar_error(); return; }
  for (std::uint8_t i = 0; i < n; ++i) {
    const std::uint32_t numero = lector.leer_u32();
    const std::uint8_t tipo = lector.leer_u8();
    const std::uint8_t estado = lector.leer_u8();
    if (!lector.ok() || numero == 0 || tipo > 2 || estado > 3) { lector.marcar_error(); return; }
    EstadoDeUnReporte reporte;
    reporte.numero = numero;
    reporte.tipo = tipo;
    reporte.estado = static_cast<EstadoDeReporte>(estado);
    salida.reportes.push_back(reporte);
  }
  mensaje = salida;
}
}
