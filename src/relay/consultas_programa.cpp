#include "relay/consultas.h"
#include "common/cifrado/secreto.h"
#include "relay/filtros.h"
#include <iterator>

namespace ventrik::relay {

namespace {

void pedir_prueba(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto pedido = leer_o_cortar<protocolo::RelayPedirPrueba>(consulta, marco);
  if (!pedido) {
    return;
  }

  protocolo::NumeroDePrueba numero{};
  const InicioDePrueba inicio =
      contexto.pruebas.pedir(consulta.id, consulta.conexion.origen(), *pedido, contexto.redes, numero, ahora);

  switch (inicio) {
    case InicioDePrueba::numero: {
      protocolo::RelayNumeroDePrueba respuesta;
      respuesta.numero = numero;
      consulta.conexion.mandar(respuesta);
      contexto.registro.avisar(EventoRelay::prueba_de_puerto, consulta.conexion.origen(), ahora);
      break;
    }
    case InicioDePrueba::misma_red: {
      protocolo::RelayResultadoDePrueba respuesta;
      respuesta.tcp = protocolo::ResultadoDePrueba::misma_red;
      respuesta.udp = protocolo::ResultadoDePrueba::misma_red;
      consulta.conexion.mandar(respuesta);
      break;
    }
    case InicioDePrueba::demasiadas:
    case InicioDePrueba::ocupado: {
      protocolo::RelayResultadoDePrueba respuesta;
      respuesta.tcp = protocolo::ResultadoDePrueba::demasiadas;
      respuesta.udp = protocolo::ResultadoDePrueba::demasiadas;
      consulta.conexion.mandar(respuesta);
      break;
    }
  }

  cifrado::borrar(numero);
}

void buscar_codigo(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto pedido = leer_o_cortar<protocolo::RelayBuscarCodigo>(consulta, marco);
  if (!pedido) {
    return;
  }

  const red::ClaveDeIp clave = servidor::clave_de_tope(consulta.conexion.origen());
  if (contexto.busquedas.find(clave) == contexto.busquedas.end() &&
      contexto.busquedas.size() >= kMaximoIpsDeBusqueda) {
    for (auto it = contexto.busquedas.begin(); it != contexto.busquedas.end();) {
      it = it->second.llena(ahora) ? contexto.busquedas.erase(it) : std::next(it);
    }
    if (contexto.busquedas.size() >= kMaximoIpsDeBusqueda) {
      negar(consulta, protocolo::TipoMensaje::relay_buscar_codigo, protocolo::MotivoRelay::demasiado_rapido);
      return;
    }
  }

  const double por_minuto = static_cast<double>(contexto.opciones.busquedas_por_minuto_por_ip);
  auto& cubeta = contexto.busquedas.try_emplace(clave, por_minuto, por_minuto / 60.0, ahora).first->second;
  if (!cubeta.tomar(ahora)) {
    negar(consulta, protocolo::TipoMensaje::relay_buscar_codigo, protocolo::MotivoRelay::demasiado_rapido);
    return;
  }

  const auto id = contexto.codigos.buscar(pedido->huella_lenta, ahora_ms_de_pared());
  ServidorAnotado* encontrado = id ? contexto.servidores.por_id(*id) : nullptr;
  if (encontrado == nullptr) {
    negar(consulta, protocolo::TipoMensaje::relay_buscar_codigo, protocolo::MotivoRelay::no_esta);
    return;
  }

  protocolo::RelayCodigo respuesta;
  respuesta.huella_servidor = encontrado->huella;
  respuesta.prueba = contexto.codigos.prueba_de(pedido->huella_lenta);
  consulta.conexion.mandar(respuesta);
}

}

void atender_programa(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  switch (static_cast<protocolo::TipoMensaje>(marco.tipo)) {
    case protocolo::TipoMensaje::relay_pedir_prueba:
      pedir_prueba(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::relay_probar:
      if (!leer_o_cortar<protocolo::RelayProbar>(consulta, marco)) {
        return;
      }
      if (!contexto.pruebas.probar(consulta.id, ahora)) {
        negar(consulta, protocolo::TipoMensaje::relay_probar, protocolo::MotivoRelay::no_esta);
      }
      break;
    case protocolo::TipoMensaje::relay_buscar_codigo:
      buscar_codigo(consulta, marco, contexto, ahora);
      break;
    default:
      consulta.conexion.cortar();
      break;
  }
}

}
