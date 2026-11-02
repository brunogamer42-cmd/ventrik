#include "server/archivos.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace ventrik::servidor {
namespace {
using protocolo::EstadoArchivo;

template <typename Duracion>
std::uint64_t ms_de(Duracion duracion) {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(duracion).count());
}
}

void Puesto::decidir(Guardado& archivo) {
  if (reglas_.antivirus && opciones_.antivirus) {
    archivo.en_cuarentena = true;
    if (std::find(cuarentena_.begin(), cuarentena_.end(), archivo.id) == cuarentena_.end()) {
      cuarentena_.push_back(archivo.id);
    }
    return;
  }
  if (archivo.datos.con_contrasena) {
    publicar(archivo, EstadoArchivo::con_contrasena);
  } else if (!reglas_.antivirus ||
             reglas_.config.si_no_se_puede == protocolo::SiNoSePuedeAnalizar::publicar_sin_analizar) {
    publicar(archivo, EstadoArchivo::sin_analizar);
  } else {
    no_publicar(archivo, EstadoArchivo::no_se_pudo_analizar);
  }
}

std::vector<PedidoDeAnalisis> Puesto::para_analizar() {
  std::vector<PedidoDeAnalisis> tanda;
  std::uint64_t bytes = 0;
  while (!cuarentena_.empty() && tanda.size() < opciones_.tanda_archivos) {
    const auto encontrado = archivos_.find(cuarentena_.front());
    if (encontrado == archivos_.end() || !encontrado->second.en_cuarentena) {
      cuarentena_.pop_front();
      continue;
    }
    const Guardado& archivo = encontrado->second;
    if (!tanda.empty() && bytes + archivo.tamano > opciones_.tanda_bytes) {
      break;
    }
    PedidoDeAnalisis pedido;
    pedido.id = archivo.id;
    pedido.ruta = ruta_de(archivo.id);
    pedido.copia = opciones_.carpeta + kSubcarpetaAnalisis + L"\\" + nombre_con(archivo.id, kExtensionAnalisis);
    pedido.tamano = archivo.tamano;
    pedido.clave = clave_de(archivo.id);
    bytes += archivo.tamano;
    tanda.push_back(std::move(pedido));
    cuarentena_.pop_front();
  }
  return tanda;
}

void Puesto::analizados(std::vector<Analizado> resultados) {
  for (const Analizado& analizado : resultados) {
    const auto encontrado = archivos_.find(analizado.id);
    if (encontrado == archivos_.end() || !encontrado->second.en_cuarentena) {
      continue;
    }
    Guardado& archivo = encontrado->second;
    archivo.en_cuarentena = false;
    switch (analizado.resultado.conclusion) {
      case antivirus::Conclusion::limpio:
        publicar(archivo, archivo.datos.con_contrasena ? EstadoArchivo::con_contrasena : EstadoArchivo::analizado);
        break;
      case antivirus::Conclusion::virus:
        bloquear(archivo, EstadoArchivo::bloqueado, analizado.resultado.firma);
        break;
      case antivirus::Conclusion::bloqueado_por_windows:
        bloquear(archivo, EstadoArchivo::bloqueado_por_windows, "Windows");
        break;
      case antivirus::Conclusion::no_se_pudo:
        if (archivo.datos.con_contrasena) {
          publicar(archivo, EstadoArchivo::con_contrasena);
        } else if (reglas_.config.si_no_se_puede == protocolo::SiNoSePuedeAnalizar::publicar_sin_analizar) {
          publicar(archivo, EstadoArchivo::sin_analizar);
        } else {
          no_publicar(archivo, EstadoArchivo::no_se_pudo_analizar);
        }
        break;
    }
  }
}

void Puesto::publicar(Guardado& archivo, protocolo::EstadoArchivo estado) {
  archivo.publicando = true;
  archivo.destino = estado;
  protocolo::Adjunto adjunto;
  adjunto.id = archivo.id;
  adjunto.nombre = archivo.datos.nombre;
  adjunto.tamano = archivo.tamano;
  adjunto.huella = archivo.datos.huella;
  adjunto.tipo = archivo.datos.tipo;
  adjunto.marca = static_cast<std::uint8_t>(estado);
  entorno_.avisar(ParaPublicar{archivo.id, archivo.canal, archivo.autor, std::move(adjunto)});
}

void Puesto::publicado(const protocolo::IdArchivo& id, bool bien) {
  const auto encontrado = archivos_.find(id);
  if (encontrado == archivos_.end() || !encontrado->second.publicando) {
    return;
  }
  Guardado& archivo = encontrado->second;
  archivo.publicando = false;
  if (bien) {
    archivo.estado = archivo.destino;
    avisar_al_autor(archivo, archivo.destino);
    return;
  }
  avisar_al_autor(archivo, EstadoArchivo::ya_no_esta);
  por_borrar(archivo);
}

void Puesto::no_publicar(Guardado& archivo, protocolo::EstadoArchivo estado) {
  avisar_al_autor(archivo, estado);
  por_borrar(archivo);
}

void Puesto::bloquear(Guardado& archivo, protocolo::EstadoArchivo estado, const std::string& firma) {
  avisar_al_autor(archivo, estado);
  contar_bloqueo(archivo.autor, firma, entorno_.ahora_ms(), estado == EstadoArchivo::bloqueado_por_windows);
  por_borrar(archivo);
}

void Puesto::avisar_al_autor(const Guardado& archivo, protocolo::EstadoArchivo estado) {
  protocolo::EstadoDeArchivo mensaje;
  mensaje.archivo = archivo.id;
  mensaje.canal = archivo.canal;
  mensaje.estado = static_cast<std::uint8_t>(estado);
  entorno_.avisar(EstadoParaElAutor{archivo.autor, mensaje});
}

void Puesto::contar_bloqueo(const ClaveDeUsuario& clave, const std::string& firma, std::uint64_t ahora_ms,
                            bool de_windows) {
  Autor& autor = autores_[clave];
  std::deque<std::uint64_t>& bloqueos = de_windows ? autor.bloqueos_de_windows_ms : autor.bloqueos_ms;
  const std::size_t para_frenar = de_windows ? opciones_.bloqueos_de_windows_para_frenar : opciones_.bloqueos_para_frenar;
  bloqueos.push_back(ahora_ms);
  while (!bloqueos.empty() && bloqueos.front() + ms_de(opciones_.ventana_de_bloqueos) <= ahora_ms) {
    bloqueos.pop_front();
  }
  if (bloqueos.size() >= para_frenar) {
    autor.sin_subir_hasta_ms = ahora_ms + ms_de(opciones_.sin_subir_tras_bloqueos);
  }
  autor.ultima_firma = firma;
  if (autor.ultimo_aviso_ms == 0 || ahora_ms >= autor.ultimo_aviso_ms + ms_de(opciones_.entre_avisos)) {
    entorno_.avisar(AvisoDeBloqueo{clave, detalle_de_bloqueo(autor.avisos_juntados + 1, firma)});
    autor.ultimo_aviso_ms = std::max<std::uint64_t>(ahora_ms, 1);
    autor.avisos_juntados = 0;
    return;
  }
  ++autor.avisos_juntados;
}

void Puesto::avisos_pendientes(std::uint64_t ahora_ms) {
  for (auto& [clave, autor] : autores_) {
    if (autor.avisos_juntados > 0 && ahora_ms >= autor.ultimo_aviso_ms + ms_de(opciones_.entre_avisos)) {
      entorno_.avisar(AvisoDeBloqueo{clave, detalle_de_bloqueo(autor.avisos_juntados, autor.ultima_firma)});
      autor.ultimo_aviso_ms = ahora_ms;
      autor.avisos_juntados = 0;
    }
  }
}

}
