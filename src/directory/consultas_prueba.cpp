#include "directory/consultas_directorio.h"

#include "common/cifrado/secreto.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include "directory/libro_piezas.h"

namespace ventrik::directorio {

void pedir_prueba(ConsultaDirectorio& consulta, const protocolo::Marco& marco,
                  ContextoDirectorio& contexto, Instante ahora) {
  auto pedido = leer_o_cortar<protocolo::RelayPedirPrueba>(consulta, marco);
  if (!pedido) {
    return;
  }

  const auto origen = consulta.conexion.origen();
  auto copia = origen;
  copia.puerto = red::kPuertoRelay;
  const bool no_publica =
      !protocolo::es_direccion_aceptable(copia, protocolo::ReglasDeEnlace{});

  const bool es_127 = origen.familia == red::Familia::ipv4 &&
                      (origen.ipv4 >> 24) == 127u;

  if (no_publica && !(contexto.opciones.pruebas.probar_esta_pc && es_127)) {
    negar(consulta, protocolo::TipoMensaje::relay_pedir_prueba,
          Negativa{protocolo::MotivoDirectorio::no_permitido, 600});
    return;
  }

  protocolo::NumeroDePrueba numero{};
  const auto inicio = contexto.pruebas.pedir(consulta.id, origen, *pedido,
                                             contexto.donde.redes, numero, ahora);

  if (inicio == relay::InicioDePrueba::numero) {
    protocolo::RelayNumeroDePrueba respuesta;
    respuesta.numero = numero;
    consulta.conexion.mandar(respuesta);
    contexto.registro.avisar(EventoDirectorio::prueba_de_puerto, origen, ahora);
  } else if (inicio == relay::InicioDePrueba::misma_red) {
    protocolo::RelayResultadoDePrueba resultado;
    resultado.tcp = protocolo::ResultadoDePrueba::misma_red;
    resultado.udp = protocolo::ResultadoDePrueba::misma_red;
    consulta.conexion.mandar(resultado);
  } else if (inicio == relay::InicioDePrueba::demasiadas ||
             inicio == relay::InicioDePrueba::ocupado) {
    protocolo::RelayResultadoDePrueba resultado;
    resultado.tcp = protocolo::ResultadoDePrueba::demasiadas;
    resultado.udp = protocolo::ResultadoDePrueba::demasiadas;
    consulta.conexion.mandar(resultado);
  }

  cifrado::borrar(numero);
}

void probar(ConsultaDirectorio& consulta, const protocolo::Marco& marco,
            ContextoDirectorio& contexto, Instante ahora) {
  if (!leer_o_cortar<protocolo::RelayProbar>(consulta, marco)) {
    return;
  }

  if (!contexto.pruebas.probar(consulta.id, ahora)) {
    negar(consulta, protocolo::TipoMensaje::relay_probar,
          Negativa{protocolo::MotivoDirectorio::no_esta, 0});
  }
}

}
