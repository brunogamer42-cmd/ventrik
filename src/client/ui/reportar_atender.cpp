#include "client/ui/reportar.h"
#include <chrono>
#include <cstddef>
#include <utility>
#include "common/protocol/pedidos.h"
#include "client/registro_del_programa.h"

namespace ventrik::ui {

bool Reportar::atender(const std::vector<protocolo::RelayConocido>& directorios) {
  const auto ahora = std::chrono::steady_clock::now();
  bool cambio = false;
  const bool libre = !buzon_.hablando();
  const std::optional<cliente::FinDelBuzon> fin = buzon_.resultado();
  if (fin.has_value()) {
    if (enviando_.has_value()) {
      const std::size_t cual = *enviando_;
      enviando_.reset();
      cliente::despues_de_mandar(reportes_, cual, *fin, plan_, ahora);
      cliente::guardar_reportes(carpeta_, reportes_);
      cambio = true;
      switch (fin->resultado) {
        case cliente::ResultadoDelBuzon::listo:
          if (fin->numero != 0) {
            cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::reporte_enviado);
            const std::string nombre = protocolo::nombre_de_reporte(fin->numero);
            pantalla_.aviso = con_datos(texto(pantalla_.idioma, Clave::reportar_aviso_enviado), { nombre });
          }
          break;
        case cliente::ResultadoDelBuzon::sin_buzon:
          cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::reporte_sin_buzon);
          pantalla_.aviso = std::string(texto(pantalla_.idioma, Clave::reportar_aviso_guardado));
          break;
        default:
          cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::reporte_negado, static_cast<std::uint32_t>(fin->resultado), fin->segundos);
          pantalla_.aviso = std::string(texto(pantalla_.idioma, Clave::reportar_aviso_guardado));
          break;
      }
    } else {
      if (fin->resultado == cliente::ResultadoDelBuzon::listo) {
        cliente::aplicar_estados(reportes_, fin->estados);
        cliente::guardar_reportes(carpeta_, reportes_);
      } else {
        pantalla_.sin_respuesta = true;
      }
      pantalla_.consultando = false;
      pantalla_.mios = reportes_;
      cambio = true;
    }
  }
  if (libre) {
    if (consultar_) {
      const auto secretos = secretos_enviados(reportes_);
      if (!secretos.empty()) {
        const auto buzon = cliente::buzon_de_reportes(directorios);
        if (buzon.has_value()) {
          cliente::PedidoAlBuzon pedido;
          pedido.consulta = protocolo::DirectorioConsultarReportes{};
          pedido.consulta->secretos = std::move(secretos);
          buzon_.empezar(*buzon, std::move(pedido));
        } else {
          pantalla_.sin_respuesta = true;
          pantalla_.consultando = false;
        }
      } else {
        pantalla_.consultando = false;
      }
      consultar_ = false;
      cambio = true;
    } else {
      const std::optional<std::size_t> i = cliente::que_mandar(reportes_, plan_, ahora);
      if (i.has_value()) {
        const auto buzon = cliente::buzon_de_reportes(directorios);
        if (buzon.has_value()) {
          const auto reporte = protocolo::leer_mensaje<protocolo::DirectorioMandarReporte>(reportes_[*i].cuerpo);
          if (reporte.has_value()) {
            cliente::PedidoAlBuzon pedido;
            pedido.reporte = std::move(*reporte);
            buzon_.empezar(*buzon, std::move(pedido));
            enviando_ = *i;
            cambio = true;
          } else {
            reportes_.erase(reportes_.begin() + static_cast<std::ptrdiff_t>(*i));
            cliente::guardar_reportes(carpeta_, reportes_);
          }
        } else {
          cliente::FinDelBuzon sin;
          sin.resultado = cliente::ResultadoDelBuzon::sin_buzon;
          cliente::despues_de_mandar(reportes_, *i, sin, plan_, ahora);
          cliente::guardar_reportes(carpeta_, reportes_);
          cliente::registro_del_programa().anotar(cliente::EventoDelPrograma::reporte_sin_buzon);
          cambio = true;
        }
      }
    }
  }
  return cambio;
}

}
