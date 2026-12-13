#include "client/ui/reportar.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include "common/cifrado/inicio.h"
#include "client/horas.h"
#include "client/reportes.h"
#include "client/registro_del_programa.h"

namespace ventrik::ui {

namespace {

void avisar(PantallaReportar& p, Clave c) {
  p.aviso = std::string(texto(p.idioma, c));
}

}

void Reportar::enviar() {
  cliente::Secreto secreto{};
  if (cifrado::aleatorio(nullptr, secreto.data(), secreto.size()) != 0) {
    avisar(pantalla_, Clave::reportar_aviso_no_se_guardo);
    return;
  }
  if (!datos_.has_value()) {
    avisar(pantalla_, Clave::reportar_aviso_vacio);
    return;
  }
  std::optional<protocolo::DirectorioMandarReporte> reporte =
      armar_reporte(formulario_de(pantalla_), *datos_, pantalla_.idioma, secreto);
  if (!reporte.has_value()) {
    avisar(pantalla_, Clave::reportar_aviso_vacio);
    return;
  }
  std::optional<cliente::ReporteGuardado> guardado =
      cliente::guardar_como_pendiente(*reporte, cliente::ahora_ms());
  if (!guardado.has_value()) {
    avisar(pantalla_, Clave::reportar_aviso_no_se_guardo);
    return;
  }
  std::optional<std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte>> mandando;
  if (enviando_ && *enviando_ < reportes_.size()) mandando = reportes_[*enviando_].secreto;
  const bool lleno = reportes_.size() >= cliente::kMaximoReportesGuardados;
  std::vector<cliente::ReporteGuardado> copia = reportes_;
  cliente::agregar_reporte(reportes_, std::move(*guardado));
  if (!cliente::guardar_reportes(carpeta_, reportes_)) {
    reportes_ = std::move(copia);
    avisar(pantalla_, Clave::reportar_aviso_no_se_guardo);
    return;
  }
  if (mandando) {
    const auto it = std::find_if(reportes_.begin(), reportes_.end(),
        [&](const cliente::ReporteGuardado& r) { return r.secreto == *mandando; });
    enviando_.reset();
    if (it != reportes_.end()) enviando_ = static_cast<std::size_t>(it - reportes_.begin());
  }
  std::ptrdiff_t pendientes = std::count_if(reportes_.begin(), reportes_.end(),
      [](const cliente::ReporteGuardado& r) {
        return r.estado == cliente::EstadoLocalDeReporte::pendiente;
      });
  cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::reporte_guardado,
      static_cast<std::uint32_t>(pendientes));
  plan_.proximo = std::chrono::steady_clock::now();
  avisar(pantalla_, lleno ? Clave::reportar_aviso_lleno : Clave::reportar_aviso_enviando);
  std::fill(pantalla_.que_paso.begin(), pantalla_.que_paso.end(), 0);
  std::fill(pantalla_.haciendo.begin(), pantalla_.haciendo.end(), 0);
  std::fill(pantalla_.contacto.begin(), pantalla_.contacto.end(), 0);
  pantalla_.despues_de_un_cierre = false;
  pantalla_.ver_previa = false;
  pantalla_.previa.clear();
}

}
