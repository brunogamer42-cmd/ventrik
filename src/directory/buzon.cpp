#include "directory/buzon.h"

#include "common/protocol/directorio_reportes.h"
#include "common/protocol/relay.h"
#include "common/version.h"
#include <string>
#include <utility>

namespace ventrik::directorio {

namespace {

void mandar_recibido(ConsultaDirectorio& consulta, std::uint32_t numero) {
  protocolo::DirectorioReporteRecibido mensaje;
  mensaje.numero = numero;
  consulta.conexion.mandar(mensaje);
  consulta.conexion.despedir();
}

}

void mandar_reporte(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto,
                    Instante ahora) {
  if (!contexto.base || !contexto.buzon) {
    negar(consulta, protocolo::TipoMensaje::directorio_mandar_reporte,
          Negativa{protocolo::MotivoDirectorio::no_permitido, 0});
    return;
  }
  auto mensaje = leer_o_cortar<protocolo::DirectorioMandarReporte>(consulta, marco);
  if (!mensaje) {
    return;
  }
  const auto origen = consulta.conexion.origen();
  if (consulta.dificultad > 0 &&
      !protocolo::prueba_de_trabajo_valida(consulta.desafio, contexto.huella, mensaje->prueba_de_trabajo,
                                           consulta.dificultad)) {
    negar(consulta, protocolo::TipoMensaje::directorio_mandar_reporte,
          Negativa{protocolo::MotivoDirectorio::prueba_de_trabajo, 0});
    contexto.registro.avisar(EventoDirectorio::prueba_de_trabajo_mala, origen, ahora);
    return;
  }
  if (auto numero = contexto.base->buscar_reporte(mensaje->secreto)) {
    mandar_recibido(consulta, *numero);
    return;
  }
  auto espera = contexto.buzon->reportar(origen, ahora);
  if (espera) {
    negar(consulta, protocolo::TipoMensaje::directorio_mandar_reporte,
          Negativa{protocolo::MotivoDirectorio::demasiado_rapido, *espera});
    return;
  }
  ReporteDelBuzon reporte;
  reporte.secreto = mensaje->secreto;
  reporte.tipo = static_cast<std::uint8_t>(mensaje->tipo);
  reporte.cierre = mensaje->despues_de_un_cierre;
  reporte.texto = mensaje->texto;
  reporte.contacto = mensaje->contacto;
  if (mensaje->datos) {
    reporte.version = a_texto(mensaje->datos->version);
    reporte.compilacion = static_cast<std::uint8_t>(mensaje->datos->compilacion);
    reporte.tecnicos = mensaje->datos->windows + "\n" + mensaje->datos->procesador + "\n" +
                       std::to_string(mensaje->datos->memoria_mb) + "\n" + mensaje->datos->registro;
  } else {
    reporte.version.clear();
    reporte.compilacion = 0;
    reporte.tecnicos.clear();
  }
  reporte.recibido = contexto.ms_de_pared / 3600000 * 3600000;
  reporte.tamano = marco.cuerpo.size();
  auto resultado = contexto.base->guardar_reporte(reporte);
  switch (resultado.como) {
    case AlGuardar::guardado:
      contexto.buzon->contar_recibido();
      mandar_recibido(consulta, resultado.numero);
      break;
    case AlGuardar::ya_estaba:
      mandar_recibido(consulta, resultado.numero);
      break;
    case AlGuardar::lleno:
      negar(consulta, protocolo::TipoMensaje::directorio_mandar_reporte,
            Negativa{protocolo::MotivoDirectorio::buzon_lleno, kSegundosBuzonLleno});
      contexto.registro.avisar(EventoDirectorio::buzon_lleno);
      break;
    case AlGuardar::fallo:
      negar(consulta, protocolo::TipoMensaje::directorio_mandar_reporte,
            Negativa{protocolo::MotivoDirectorio::no_permitido, 0});
      contexto.registro.avisar(EventoDirectorio::error_base, "reportes");
      break;
  }
}

void consultar_reportes(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto,
                        Instante ahora) {
  if (!contexto.base || !contexto.buzon) {
    negar(consulta, protocolo::TipoMensaje::directorio_consultar_reportes,
          Negativa{protocolo::MotivoDirectorio::no_permitido, 0});
    return;
  }
  auto mensaje = leer_o_cortar<protocolo::DirectorioConsultarReportes>(consulta, marco);
  if (!mensaje) {
    return;
  }
  const auto origen = consulta.conexion.origen();
  auto espera = contexto.buzon->consultar(origen, ahora);
  if (espera) {
    negar(consulta, protocolo::TipoMensaje::directorio_consultar_reportes,
          Negativa{protocolo::MotivoDirectorio::demasiado_rapido, *espera});
    return;
  }
  auto estados = contexto.base->estados_de_reportes(mensaje->secretos);
  if (estados.empty()) {
    negar(consulta, protocolo::TipoMensaje::directorio_consultar_reportes,
          Negativa{protocolo::MotivoDirectorio::no_esta, 0});
    return;
  }
  protocolo::DirectorioEstadoDeReportes respuesta;
  respuesta.reportes = std::move(estados);
  consulta.conexion.mandar(respuesta);
  consulta.conexion.despedir();
}

}
