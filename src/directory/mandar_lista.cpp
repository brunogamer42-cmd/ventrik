#include "directory/consultas_directorio.h"

#include "common/protocol/directorio_lista.h"
#include "common/protocol/relay.h"

#include <chrono>

namespace ventrik::directorio {

void pedir_lista(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora) {
  auto mensaje = leer_o_cortar<protocolo::DirectorioPedirLista>(consulta, marco);
  if (!mensaje) {
    return;
  }
  const auto origen = consulta.conexion.origen();

  if (ahora < contexto.libro.sin_lista_hasta()) {
    const auto falta = contexto.libro.sin_lista_hasta() - ahora + std::chrono::milliseconds(999);
    const auto segundos = std::chrono::duration_cast<std::chrono::seconds>(falta).count();
    negar(consulta, protocolo::TipoMensaje::directorio_pedir_lista,
          Negativa{protocolo::MotivoDirectorio::demasiado_rapido, static_cast<std::uint32_t>(segundos)});
    return;
  }

  auto foto = contexto.libro.foto(ahora, contexto.ms_de_pared);
  if (!foto) {
    negar(consulta, protocolo::TipoMensaje::directorio_pedir_lista,
          Negativa{protocolo::MotivoDirectorio::demasiado_rapido, 10});
    return;
  }

  if (mensaje->version == foto->version) {
    consulta.conexion.mandar(protocolo::DirectorioSinCambios{foto->version});
    consulta.conexion.despedir();
    return;
  }

  if (consulta.dificultad > 0 &&
      !protocolo::prueba_de_trabajo_valida(consulta.desafio, contexto.huella, mensaje->prueba_de_trabajo,
                                           consulta.dificultad)) {
    negar(consulta, protocolo::TipoMensaje::directorio_pedir_lista,
          Negativa{protocolo::MotivoDirectorio::prueba_de_trabajo, 0});
    contexto.registro.avisar(EventoDirectorio::prueba_de_trabajo_mala, origen, ahora);
    return;
  }

  if (!contexto.consultas.empezar_lista()) {
    negar(consulta, protocolo::TipoMensaje::directorio_pedir_lista,
          Negativa{protocolo::MotivoDirectorio::demasiado_rapido, 10});
    return;
  }

  auto negativa = contexto.listas.pedir(origen, foto->bytes, ahora);
  if (negativa) {
    contexto.consultas.terminar_lista();
    negar(consulta, protocolo::TipoMensaje::directorio_pedir_lista,
          Negativa{protocolo::MotivoDirectorio::demasiado_rapido, *negativa});
    contexto.registro.avisar(EventoDirectorio::demasiado_rapido, origen, ahora);
    return;
  }

  consulta.foto = foto;
  consulta.ultimo_avance = ahora;
  consulta.siguiente_parte = 0;
  contexto.registro.avisar(EventoDirectorio::listado, origen, ahora);
  seguir_lista(consulta);
}

void seguir_lista(ConsultaDirectorio& consulta) {
  while (consulta.foto && consulta.siguiente_parte < consulta.foto->marcos.size() &&
         consulta.conexion.por_enviar().size() < protocolo::kMaximoBytesParte && !consulta.conexion.cortada()) {
    consulta.conexion.mandar_armado(consulta.foto->marcos[consulta.siguiente_parte]);
    ++consulta.siguiente_parte;
  }
  if (consulta.foto && consulta.siguiente_parte == consulta.foto->marcos.size() && !consulta.conexion.despedida()) {
    consulta.conexion.despedir();
  }
}

}
