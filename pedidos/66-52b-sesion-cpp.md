# Pedido 66-52b: `src/client/sesion.cpp`, entrar con un código corto por el relay (borrador revisado)

Archivo grande que ya existe. Un borrador anterior ya compiló y pasó todas las pruebas: aplicá exactamente estos bloques BUSCAR/REEMPLAZAR, sin cambiar nada más. No toques ninguna otra línea.

Ya existen: `client/codigo_por_relay.h` (`buscar_codigo`, `Busqueda`, `CodigoEncontrado`), `Clave::conectar_codigo_no_esta`, `Clave::conectar_sin_relay`, `EstadoConexion::codigo_no_esta`, `EstadoConexion::sin_relay`, `OpcionesSesion::buscar_codigo`, `OpcionesSesion::relay_del_codigo`, `IntentoDeConexion::por_relay` y `IntentoDeConexion::huella_del_codigo`, `OpcionesConexion::relay`, `OpcionesConexion::sin_directos`, `ResultadoConexion::por_relay`.

## Cambio 1

<<<<<<< BUSCAR
#include <gsl/gsl>

#include "client/voz_primero.h"
=======
#include <gsl/gsl>

#include "client/codigo_por_relay.h"
#include "client/voz_primero.h"
>>>>>>> FIN

## Cambio 2

<<<<<<< BUSCAR
    case EstadoConexion::invitacion_gastada: return std::string(texto(idioma, Clave::conectar_invitacion_gastada));
    case EstadoConexion::solo_con_invitacion: return std::string(texto(idioma, Clave::conectar_solo_con_invitacion));
    default: return std::string(texto(idioma, Clave::conectar_error_interno));
=======
    case EstadoConexion::invitacion_gastada: return std::string(texto(idioma, Clave::conectar_invitacion_gastada));
    case EstadoConexion::solo_con_invitacion: return std::string(texto(idioma, Clave::conectar_solo_con_invitacion));
    case EstadoConexion::codigo_no_esta: return std::string(texto(idioma, Clave::conectar_codigo_no_esta));
    case EstadoConexion::sin_relay: return std::string(texto(idioma, Clave::conectar_sin_relay));
    default: return std::string(texto(idioma, Clave::conectar_error_interno));
>>>>>>> FIN

## Cambio 3

<<<<<<< BUSCAR
    };
  }
  auto resultado = conectar(destino_, huella_, quien_, conexion);
  if (resultado.estado == EstadoConexion::conectado) {
    destino_ = resultado.destino;
  }
  quien_.contrasena.reset();
  quien_.identidad.reset();
  quien_.llaves.reset();
  quien_.tocar_llave = nullptr;
  publicar(IntentoDeConexion{resultado.estado, resultado.version_pedida, resultado.cifrado,
                             resultado.presentado, resultado.espera, resultado.cambio, resultado.original, destino_});
  if (resultado.estado != EstadoConexion::conectado || !resultado.abierta || !resultado.abierta->confirmada()) {
=======
    };
  }
  auto olvidar = [this] {
    quien_.contrasena.reset();
    quien_.identidad.reset();
    quien_.llaves.reset();
    quien_.tocar_llave = nullptr;
  };

  if (opciones_.buscar_codigo) {
    if (!opciones_.relay_del_codigo) {
      publicar(IntentoDeConexion{EstadoConexion::sin_relay});
      olvidar();
      return;
    }
    const auto hallado = buscar_codigo(*opciones_.relay_del_codigo, *opciones_.buscar_codigo,
                                       conexion.tiempo_para_conectar + conexion.tiempo_para_saludar, conexion.cancelar);
    if (hallado.busqueda == Busqueda::no_esta) {
      publicar(IntentoDeConexion{EstadoConexion::codigo_no_esta});
      olvidar();
      return;
    }
    if (hallado.busqueda == Busqueda::sin_relay) {
      publicar(IntentoDeConexion{EstadoConexion::sin_relay});
      olvidar();
      return;
    }
    huella_ = cifrado::Huella(hallado.huella_servidor);
    conexion.relay = opciones_.relay_del_codigo->camino;
    conexion.sin_directos = true;
  }

  auto resultado = conectar(destino_, huella_, quien_, conexion);
  olvidar();
  if (resultado.estado == EstadoConexion::conectado) {
    destino_ = resultado.destino;
  }
  publicar(IntentoDeConexion{resultado.estado, resultado.version_pedida, resultado.cifrado,
                             resultado.presentado, resultado.espera, resultado.cambio, resultado.original, destino_,
                             resultado.por_relay,
                             opciones_.buscar_codigo ? std::optional<cifrado::Huella::Bytes>(huella_.bytes())
                                                     : std::nullopt});
  if (resultado.estado != EstadoConexion::conectado || !resultado.abierta || !resultado.abierta->confirmada()) {
>>>>>>> FIN

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; nunca registrar el código ni la huella.
