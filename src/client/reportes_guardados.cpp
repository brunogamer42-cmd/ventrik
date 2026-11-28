#include "client/reportes_guardados.h"

#include <algorithm>
#include <array>
#include <set>

#include "common/archivos.h"
#include "common/cifrado/secreto.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/pedidos.h"

namespace ventrik::cliente {
namespace {
std::wstring ruta_de_reportes(const std::wstring& carpeta) {
  return carpeta + L"\\reportes.dat";
}
}

std::vector<std::uint8_t> armar_reportes_guardados(const std::vector<ReporteGuardado>& reportes) {
  if (reportes.size() > kMaximoReportesGuardados) {
    return {};
  }
  protocolo::Escritor escritor;
  escritor.escribir_u32(0x50524B56u);
  escritor.escribir_u16(1);
  escritor.escribir_u8(static_cast<std::uint8_t>(reportes.size()));
  for (const ReporteGuardado& reporte : reportes) {
    if (reporte.cuerpo.size() > protocolo::kMaximoBytesReporte) {
      return {};
    }
    escritor.escribir_u8(static_cast<std::uint8_t>(reporte.estado));
    escritor.escribir_bytes(reporte.secreto);
    escritor.escribir_u8(static_cast<std::uint8_t>(reporte.tipo));
    escritor.escribir_u64(reporte.creado_ms);
    escritor.escribir_u8(reporte.intentos);
    escritor.escribir_u32(reporte.numero);
    escritor.escribir_u8(static_cast<std::uint8_t>(reporte.ultimo_estado));
    if (reporte.estado == EstadoLocalDeReporte::enviado) {
      escritor.escribir_u16(0);
    } else {
      escritor.escribir_u16(static_cast<std::uint16_t>(reporte.cuerpo.size()));
      escritor.escribir_bytes(reporte.cuerpo);
    }
  }
  if (!escritor.ok() || escritor.datos().size() > kMaximoArchivoReportes) {
    return {};
  }
  return escritor.datos();
}

std::optional<std::vector<ReporteGuardado>> leer_reportes_guardados(gsl::span<const std::uint8_t> datos) {
  if (datos.size() > kMaximoArchivoReportes) {
    return std::nullopt;
  }
  protocolo::Lector lector(datos);
  const std::uint32_t marca = lector.leer_u32();
  const std::uint16_t formato = lector.leer_u16();
  const std::uint8_t cantidad = lector.leer_u8();
  if (marca != 0x50524B56u || formato != 1 || static_cast<std::size_t>(cantidad) > kMaximoReportesGuardados) {
    return std::nullopt;
  }
  std::set<std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte>> secretos;
  std::vector<ReporteGuardado> resultado;
  for (std::uint8_t i = 0; i < cantidad; ++i) {
    ReporteGuardado reporte;
    const std::uint8_t estado = lector.leer_u8();
    const auto bytes_secreto = lector.leer_bytes(protocolo::kBytesSecretoDeReporte);
    std::copy(bytes_secreto.begin(), bytes_secreto.end(), reporte.secreto.begin());
    const std::uint8_t tipo = lector.leer_u8();
    const std::uint64_t creado = lector.leer_u64();
    const std::uint8_t intentos = lector.leer_u8();
    const std::uint32_t numero = lector.leer_u32();
    const std::uint8_t ultimo = lector.leer_u8();
    const std::uint16_t largo = lector.leer_u16();
    if ((estado != 1 && estado != 2) || (tipo != 1 && tipo != 2) || ultimo > 3 ||
        static_cast<std::size_t>(largo) > protocolo::kMaximoBytesReporte || (estado == 2 && largo != 0) ||
        !secretos.insert(reporte.secreto).second) {
      return std::nullopt;
    }
    reporte.estado = static_cast<EstadoLocalDeReporte>(estado);
    reporte.tipo = static_cast<protocolo::TipoDeReporte>(tipo);
    reporte.creado_ms = creado;
    reporte.intentos = intentos;
    reporte.numero = numero;
    reporte.ultimo_estado = static_cast<protocolo::EstadoDeReporte>(ultimo);
    const auto cuerpo = lector.leer_bytes(static_cast<std::size_t>(largo));
    if (!cuerpo.empty()) {
      reporte.cuerpo.assign(cuerpo.begin(), cuerpo.end());
    }
    if (reporte.estado == EstadoLocalDeReporte::pendiente) {
      if (reporte.cuerpo.empty()) {
        continue;
      }
      const auto mensaje = protocolo::leer_mensaje<protocolo::DirectorioMandarReporte>(reporte.cuerpo);
      if (!mensaje || mensaje->secreto != reporte.secreto || mensaje->tipo != reporte.tipo ||
          mensaje->prueba_de_trabajo != 0) {
        continue;
      }
    }
    resultado.push_back(std::move(reporte));
  }
  if (!lector.terminado()) {
    return std::nullopt;
  }
  return resultado;
}

void agregar_reporte(std::vector<ReporteGuardado>& reportes, ReporteGuardado nuevo) {
  while (reportes.size() >= kMaximoReportesGuardados) {
    auto elegido = reportes.end();
    for (auto it = reportes.begin(); it != reportes.end(); ++it) {
      if (it->estado == EstadoLocalDeReporte::enviado &&
          (elegido == reportes.end() || it->creado_ms < elegido->creado_ms)) {
        elegido = it;
      }
    }
    if (elegido == reportes.end()) {
      for (auto it = reportes.begin(); it != reportes.end(); ++it) {
        if (elegido == reportes.end() || it->creado_ms < elegido->creado_ms) {
          elegido = it;
        }
      }
    }
    reportes.erase(elegido);
  }
  reportes.push_back(std::move(nuevo));
}

std::vector<ReporteGuardado> cargar_reportes(const std::wstring& carpeta) {
  const std::wstring ruta = ruta_de_reportes(carpeta);
  borrar_temporales_de(ruta);
  cifrado::Secreto contenido;
  if (leer_archivo(ruta, kMaximoArchivoReportes, contenido) != LecturaArchivo::leido) {
    return {};
  }
  return leer_reportes_guardados(contenido.bytes()).value_or(std::vector<ReporteGuardado>{});
}

bool guardar_reportes(const std::wstring& carpeta, const std::vector<ReporteGuardado>& reportes) {
  const std::vector<std::uint8_t> datos = armar_reportes_guardados(reportes);
  if (datos.empty()) {
    return false;
  }
  const std::wstring ruta = ruta_de_reportes(carpeta);
  return crear_carpetas(carpeta) && escribir_archivo_completo(ruta, datos);
}
}
