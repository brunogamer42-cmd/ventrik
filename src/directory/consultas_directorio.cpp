#include "directory/consultas_directorio.h"

#include "common/cifrado/clave.h"
#include "common/cifrado/inicio.h"
#include "common/protocol/relay.h"
#include "directory/buzon.h"

namespace ventrik::directorio {
namespace {
bool tomar_tarea(ConsultaDirectorio& consulta, Tarea cual) {
  if (consulta.tarea != Tarea::ninguna) {
    consulta.conexion.cortar();
    return false;
  }
  consulta.tarea = cual;
  return true;
}
}

void atender(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora) {
  const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);

  if (tipo == protocolo::TipoMensaje::hola) {
    if (consulta.saludada) {
      consulta.conexion.cortar();
      return;
    }
    protocolo::ConfigServidor config;
    config.protocolo_minimo = 12;
    auto version = relay::saludar(consulta.conexion, marco.cuerpo, config);
    if (!version) {
      consulta.conexion.despedir();
      return;
    }
    if (cifrado::aleatorio(nullptr, consulta.desafio.data(), consulta.desafio.size()) != 0) {
      consulta.conexion.cortar();
      return;
    }
    consulta.saludada = true;
    consulta.version = *version;
    consulta.dificultad = contexto.libro.dificultad(ahora);
    protocolo::RelayDesafio desafio;
    desafio.desafio = consulta.desafio;
    desafio.dificultad = consulta.dificultad;
    consulta.conexion.mandar(desafio);
    consulta.conexion.poner_limite(ahora + contexto.opciones.plazo_de_tarea);
    consulta.conexion.cambiar_maximo(protocolo::kMaximoBytesReporte);
    return;
  }

  if (!consulta.saludada) {
    consulta.conexion.cortar();
    return;
  }

  if (tipo == protocolo::TipoMensaje::ping) {
    auto ping = leer_o_cortar<protocolo::Ping>(consulta, marco);
    if (!ping) {
      return;
    }
    protocolo::Pong pong;
    pong.marca = ping->marca;
    consulta.conexion.mandar(pong);
    return;
  }

  if (tipo == protocolo::TipoMensaje::pong) {
    leer_o_cortar<protocolo::Pong>(consulta, marco);
    return;
  }

  if (!protocolo::permitido_en_directorio(tipo, protocolo::LadoDeDirectorio::cliente)) {
    consulta.conexion.cortar();
    return;
  }

  switch (tipo) {
    case protocolo::TipoMensaje::directorio_anotar:
      if (!tomar_tarea(consulta, Tarea::anotar)) {
        return;
      }
      anotar(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::directorio_baja:
      if (!tomar_tarea(consulta, Tarea::baja)) {
        return;
      }
      dar_de_baja(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::directorio_pedir_lista:
      if (!tomar_tarea(consulta, Tarea::lista)) {
        return;
      }
      pedir_lista(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::relay_pedir_prueba:
      if (!tomar_tarea(consulta, Tarea::prueba)) {
        return;
      }
      pedir_prueba(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::relay_probar:
      if (consulta.tarea == Tarea::prueba) {
        probar(consulta, marco, contexto, ahora);
      } else {
        consulta.conexion.cortar();
      }
      break;
    case protocolo::TipoMensaje::directorio_mandar_reporte:
      if (!tomar_tarea(consulta, Tarea::reporte)) {
        return;
      }
      mandar_reporte(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::directorio_consultar_reportes:
      if (!tomar_tarea(consulta, Tarea::estado)) {
        return;
      }
      consultar_reportes(consulta, marco, contexto, ahora);
      break;
    default:
      consulta.conexion.cortar();
      break;
  }
}

void dar_de_baja(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora) {
  auto baja = leer_o_cortar<protocolo::DirectorioBaja>(consulta, marco);
  if (!baja) {
    return;
  }
  const auto origen = consulta.conexion.origen();

  auto huella_cifrado = cifrado::huella_de_publica(baja->clave);
  const auto datos_firmados = protocolo::lo_que_se_firma(protocolo::kEtiquetaBajaDirectorio, contexto.huella, consulta.desafio);
  if (!huella_cifrado || !cifrado::verificar_firma(baja->clave, datos_firmados, baja->firma)) {
    negar(consulta, protocolo::TipoMensaje::directorio_baja, Negativa{protocolo::MotivoDirectorio::firma_invalida, 0});
    contexto.registro.avisar(EventoDirectorio::firma_invalida, origen, ahora);
    contar_falla(contexto, origen, ahora);
    return;
  }

  Huella huella{huella_cifrado->bytes()};
  if (contexto.libro.dar_de_baja(huella)) {
    protocolo::DirectorioAnotado anotado;
    anotado.estado = protocolo::EstadoDeAnotacion::dado_de_baja;
    anotado.segundos_para_renovar = protocolo::kMinimoSegundosRenovar;
    consulta.conexion.mandar(anotado);
    contexto.registro.avisar(EventoDirectorio::dado_de_baja, origen, ahora);
    consulta.conexion.despedir();
    return;
  }

  negar(consulta, protocolo::TipoMensaje::directorio_baja, Negativa{protocolo::MotivoDirectorio::no_esta, 0});
}
}
