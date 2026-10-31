#include "server/archivos.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace ventrik::servidor {
namespace {
using protocolo::EstadoArchivo;
using protocolo::MotivoNegado;

constexpr std::uint64_t kUnDia = 24ull * 60 * 60 * 1000;
constexpr std::size_t kSalidaParaProducir = 2 * (protocolo::kBytesPedazo + 64);

std::int64_t micros(Instante instante) {
  return std::chrono::duration_cast<std::chrono::microseconds>(instante.time_since_epoch()).count();
}

template <typename Duracion>
std::uint64_t ms_de(Duracion duracion) {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(duracion).count());
}
}

void Puesto::bajar(Conexion& conexion, const protocolo::Bajar& pedido, Instante ahora) {
  if (buscar(conexion, pedido.transferencia) != nullptr) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
    return;
  }
  const auto encontrado = archivos_.find(pedido.archivo);
  if (encontrado == archivos_.end()) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::no_existe);
    return;
  }
  Guardado& archivo = encontrado->second;
  if (archivo.estado == EstadoArchivo::ya_no_esta || archivo.estado == EstadoArchivo::por_borrar) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::ya_no_esta);
    return;
  }
  if (!protocolo::esta_publicado(archivo.estado)) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::no_existe);
    return;
  }
  if (const auto motivo = servidor::puede_leer(conexion.permiso.persona, canales_, archivo.canal)) {
    rechazar(conexion, pedido.transferencia, *motivo);
    return;
  }
  const std::size_t por_persona = es_identidad_nueva(conexion, entorno_.ahora_ms()) ? opciones_.bajadas_por_persona_nueva
                                                                                   : opciones_.bajadas_por_persona;
  if (contar(false, &conexion.clave, nullptr) >= por_persona ||
      contar(false, nullptr, &conexion.ip) >= opciones_.bajadas_por_ip ||
      contar(false, nullptr, nullptr) >= opciones_.bajadas_en_total) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
    return;
  }
  if (pedido.desde > archivo.tamano) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::no_existe);
    return;
  }
  unsigned long error = 0;
  disco::Archivo en_disco = disco::Archivo::abrir_para_leer(ruta_de(archivo.id), error);
  const auto cabecera = en_disco.valido() ? disco::leer_cabecera_de(en_disco, error) : std::nullopt;
  if (!cabecera || cabecera->id != archivo.id || cabecera->tamano != archivo.tamano) {
    if (en_disco.valido() || disco::no_existe(error) || disco::es_del_antivirus_de_windows(error)) {
      archivo.estado = EstadoArchivo::ya_no_esta;
      cambiar_estado_en_base(archivo.id, archivo.estado);
      rechazar(conexion, pedido.transferencia, MotivoNegado::ya_no_esta);
    } else {
      rechazar(conexion, pedido.transferencia, MotivoNegado::lleno);
    }
    return;
  }
  auto clave = cabecera->cifrado ? clave_de(archivo.id) : std::nullopt;
  if (cabecera->cifrado && !clave) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::lleno);
    return;
  }
  responder(conexion, protocolo::BajadaAceptada{pedido.transferencia, archivo.tamano, archivo.datos.huella, pedido.desde});
  if (pedido.desde == archivo.tamano) {
    return;
  }
  ++archivo.abiertos;
  Transferencia bajada;
  bajada.numero = pedido.transferencia;
  bajada.subida = false;
  bajada.id = archivo.id;
  bajada.tamano = archivo.tamano;
  bajada.siguiente = pedido.desde;
  bajada.confirmado = pedido.desde;
  bajada.cabecera = *cabecera;
  bajada.archivo = std::move(en_disco);
  bajada.clave = std::move(clave);
  bajada.ventana_desde = ahora;
  conexion.transferencias.push_back(std::move(bajada));
}

void Puesto::pedir_base(Conexion& conexion, const protocolo::PedirBaseDeVirus& pedido, Instante ahora) {
  if (buscar(conexion, pedido.transferencia) != nullptr) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
    return;
  }
  if (!reglas_.comparte_base || !opciones_.base_de_virus) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::ya_no_esta);
    return;
  }
  Autor& autor = autores_[conexion.clave];
  const std::uint64_t dia = entorno_.ahora_ms() / kUnDia;
  if (autor.dia_de_bases != dia) {
    autor.dia_de_bases = dia;
    autor.bases_hoy = 0;
  }
  if (autor.bases_hoy >= opciones_.bases_por_dia) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiado_rapido);
    return;
  }
  if (contar(false, &conexion.clave, nullptr) >= opciones_.bajadas_por_persona ||
      contar(false, nullptr, &conexion.ip) >= opciones_.bajadas_por_ip ||
      contar(false, nullptr, nullptr) >= opciones_.bajadas_en_total) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::demasiados_a_la_vez);
    return;
  }
  const auto base = opciones_.base_de_virus(pedido.cual, pedido.version_que_tengo);
  unsigned long error = 0;
  disco::Archivo en_disco = base ? disco::Archivo::abrir_para_leer(base->ruta, error) : disco::Archivo();
  const auto largo = en_disco.largo();
  if (!base || !en_disco.valido() || !largo || *largo != base->tamano ||
      !protocolo::es_tamano_de_archivo_valido(base->tamano)) {
    rechazar(conexion, pedido.transferencia, MotivoNegado::ya_no_esta);
    return;
  }
  ++autor.bases_hoy;
  responder(conexion, protocolo::BajadaAceptada{pedido.transferencia, base->tamano, base->huella, 0});
  Transferencia bajada;
  bajada.numero = pedido.transferencia;
  bajada.subida = false;
  bajada.plana = true;
  bajada.tamano = base->tamano;
  bajada.archivo = std::move(en_disco);
  bajada.ventana_desde = ahora;
  conexion.transferencias.push_back(std::move(bajada));
}

void Puesto::recibido_hasta(Conexion& conexion, const protocolo::RecibidoHasta& recibido) {
  Transferencia* bajada = buscar(conexion, recibido.transferencia);
  if (bajada == nullptr) {
    return;
  }
  if (bajada->subida || recibido.hasta < bajada->confirmado || recibido.hasta > bajada->siguiente ||
      (recibido.hasta % protocolo::kBytesPedazo != 0 && recibido.hasta != bajada->tamano)) {
    conexion.cerrar = true;
    return;
  }
  bajada->confirmado = recibido.hasta;
  if (bajada->confirmado == bajada->tamano) {
    soltar(conexion, *bajada, false);
  }
}

void Puesto::producir(std::uint32_t numero_conexion, Instante ahora) {
  const auto encontrada = conexiones_.find(numero_conexion);
  if (encontrada == conexiones_.end() || encontrada->second.cerrar) {
    return;
  }
  Conexion& conexion = encontrada->second;
  velocidad::recargar(cubo_, micros(ahora));
  std::size_t total = en_vuelo();
  for (std::size_t i = 0; i < conexion.transferencias.size();) {
    Transferencia& una = conexion.transferencias[i];
    const std::size_t antes = conexion.transferencias.size();
    if (una.subida) {
      if (una.rehaciendo) {
        rehacer_huella(conexion, una);
      }
    } else {
      while (una.siguiente < una.tamano && total < opciones_.pedazos_en_vuelo_total &&
             (una.siguiente - una.confirmado) / protocolo::kBytesPedazo < opciones_.pedazos_en_vuelo &&
             conexion.salida.size() < kSalidaParaProducir && velocidad::cuanto_puedo(cubo_) > 0) {
        const std::uint64_t numero = una.siguiente / protocolo::kBytesPedazo;
        protocolo::Pedazo pedazo;
        pedazo.transferencia = una.numero;
        pedazo.desde = una.siguiente;
        unsigned long error = 0;
        bool leido = false;
        if (una.plana) {
          pedazo.datos.resize(static_cast<std::size_t>(largo_del_pedazo(una.tamano, numero)));
          leido = una.archivo.leer_en(una.siguiente, pedazo.datos, error);
        } else if (const auto claro =
                       disco::leer_pedazo(una.archivo, una.cabecera, una.clave ? &*una.clave : nullptr, numero, error)) {
          pedazo.datos.assign(claro->bytes().begin(), claro->bytes().end());
          leido = true;
        }
        if (!leido) {
          const std::uint32_t transferencia = una.numero;
          const auto archivo = una.plana ? archivos_.end() : archivos_.find(una.id);
          if (archivo != archivos_.end() && (disco::no_existe(error) || disco::es_del_antivirus_de_windows(error))) {
            archivo->second.estado = EstadoArchivo::ya_no_esta;
            cambiar_estado_en_base(archivo->first, EstadoArchivo::ya_no_esta);
          }
          soltar(conexion, una, false);
          rechazar(conexion, transferencia, MotivoNegado::ya_no_esta);
          break;
        }
        const std::size_t largo = pedazo.datos.size();
        responder(conexion, pedazo);
        velocidad::gastar(cubo_, largo);
        bytes_del_segundo_ += largo;
        una.bytes_en_ventana += largo;
        una.siguiente += largo;
        ++total;
      }
    }
    if (conexion.transferencias.size() == antes) {
      ++i;
    }
  }
}

bool Puesto::puede_leer(std::uint32_t numero_conexion, Instante ahora) {
  const auto encontrada = conexiones_.find(numero_conexion);
  if (encontrada == conexiones_.end() || encontrada->second.cerrar ||
      encontrada->second.salida.size() >= opciones_.maximo_salida / 2) {
    return false;
  }
  velocidad::recargar(cubo_, micros(ahora));
  return velocidad::cuanto_puedo(cubo_) > 0;
}

void Puesto::cortar_lentas(Instante ahora) {
  const std::uint64_t umbral = umbral_de_lentitud();
  const auto ventana = std::chrono::duration_cast<std::chrono::seconds>(opciones_.ventana_de_lentitud);
  for (auto& [numero_conexion, conexion] : conexiones_) {
    for (std::size_t i = conexion.transferencias.size(); i-- > 0;) {
      Transferencia& una = conexion.transferencias[i];
      if (una.rehaciendo || ahora - una.ventana_desde < opciones_.ventana_de_lentitud) {
        continue;
      }
      if (una.bytes_en_ventana < umbral * static_cast<std::uint64_t>(ventana.count())) {
        const std::uint32_t transferencia = una.numero;
        soltar(conexion, una, false);
        rechazar(conexion, transferencia, MotivoNegado::demasiado_lento);
        continue;
      }
      una.ventana_desde = ahora;
      una.bytes_en_ventana = 0;
    }
  }
}

Instante Puesto::revisar(Instante ahora) {
  const std::uint64_t ahora_ms = entorno_.ahora_ms();
  if (ahora - segundo_desde_ >= std::chrono::seconds(1)) {
    const auto pasados = std::chrono::duration_cast<std::chrono::milliseconds>(ahora - segundo_desde_).count();
    ritmo_medido_ = bytes_del_segundo_ * 1000 / static_cast<std::uint64_t>(std::max<long long>(pasados, 1));
    bytes_del_segundo_ = 0;
    segundo_desde_ = ahora;
    cortar_lentas(ahora);
  }
  Instante proximo = ahora + std::chrono::seconds(60);
  for (auto& [numero_conexion, conexion] : conexiones_) {
    if (!conexion.transferencias.empty()) {
      continue;
    }
    const Instante vence = conexion.ultimo_uso + opciones_.inactividad;
    if (ahora >= vence) {
      conexion.cerrar = true;
    } else {
      proximo = std::min(proximo, vence);
    }
  }
  for (auto& [id, archivo] : archivos_) {
    const bool vencida = archivo.estado == EstadoArchivo::subiendo && archivo.cambiado_ms <= ahora_ms &&
                         ahora_ms - archivo.cambiado_ms >= ms_de(opciones_.a_medias_vencen);
    if (vencida && std::none_of(conexiones_.begin(), conexiones_.end(), [&id](const auto& otra) {
          return std::any_of(otra.second.transferencias.begin(), otra.second.transferencias.end(),
                             [&id](const Transferencia& una) { return una.id == id; });
        })) {
      por_borrar(archivo);
    }
  }
  borrar_pendientes(ahora_ms);
  avisos_pendientes(ahora_ms);
  if (ahora_ms >= proxima_busqueda_ms_) {
    proxima_busqueda_ms_ = ahora_ms + ms_de(opciones_.buscar_por_borrar);
    const auto en_mi_hilo = entorno_.en_mi_hilo;
    entorno_.pedir_a_la_base([en_mi_hilo](Base& base) -> std::function<void()> {
      const auto lista = base.archivos_en(EstadoArchivo::por_borrar);
      std::vector<protocolo::IdArchivo> ids;
      for (const ArchivoGuardado& fila : lista.value_or(std::vector<ArchivoGuardado>())) {
        ids.push_back(fila.id);
      }
      if (ids.empty() || !en_mi_hilo) {
        return {};
      }
      return [en_mi_hilo, ids] { en_mi_hilo([ids](Puesto& puesto) { puesto.marcar_por_borrar(ids); }); };
    });
  }
  actualizar_ritmo(ahora);
  if (cifrar_viejos()) {
    proximo = std::min(proximo, ahora + std::chrono::milliseconds(1));
  }
  if (!borrar_.empty()) {
    proximo = std::min(proximo, ahora + std::chrono::duration_cast<std::chrono::seconds>(opciones_.reintentar_borrado));
  }
  if (pasan_archivos() || bytes_del_segundo_ > 0) {
    proximo = std::min(proximo, segundo_desde_ + std::chrono::seconds(1));
    const auto espera = velocidad::espera_para(cubo_, protocolo::kBytesPedazo);
    if (espera > 0) {
      proximo = std::min(proximo, ahora + std::chrono::microseconds(espera));
    }
  }
  return proximo;
}

}
